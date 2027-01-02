# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Native macOS qualification for public SWARA XT."""
import argparse
from importlib.metadata import version as installed_version
import json
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import signal
import subprocess
import tarfile
import time
import xml.etree.ElementTree as ET

from login_context import run_login
from pluginval_evidence import pluginval_passed
from policy import (ARCHES, AVRLIB_SHA, FORMATS, JUCE_SHA, PROFILES, SDK_SHA, SHRUTHI_SHA,
                    SOURCE, admit, check_bundle, check_linkage, digest, files_manifest, git, hosted_root,
                    require, run_process, safe_extract_tar, safe_extract_zip, verify_actual_host_output)
from reference import verify_capture

FOCUSED = (
    'SwaraXTIR3109BoardTests', 'SwaraXTIR3109SolverTests',
    'SwaraXTIR3109BufferFeedbackExperiment', 'SwaraXTFilterQualityOwnershipTests',
    'SwaraXTCutoffContractTests',
    'AvrlibHdUpperRegisterOscillatorTests', 'SwaraXTChannelTypeContractTests',
    'SwaraXTCutoffParameterTests', 'SwaraXTGuiIndexLayoutTests',
    'SwaraXTStartupShowcaseTests', 'SwaraXTStartupShowcaseTeardownTests',
    'SwaraXTStartupShowcaseAuTests', 'SwaraXTStartupShowcaseStandaloneTests', 'SwaraXTStartupShowcaseScannerTests',
    'SwaraXTAppleShowcaseSessionTests', 'SwaraXTPresetStateRestoreTests',
    'SwaraXTRestoreTransactionTests', 'SwaraXTHostSrcExactParityTests',
    'SwaraXTDspFxNativeExactParityTests', 'SwaraXTDspFxIntegratedExactParityTests',
    'SwaraXTMidiInputTuningTests', 'SwaraXTSequencerMidi-post-render',
    'SwaraXTStandaloneMidiLifecycle', 'SwaraXTShruthiFactoryPresetTests',
    'SwaraXTPlaybackRegressionTests', 'SwaraBoardGuiTests', 'SwaraXTFineFxIntegrationTests',
    'SwaraXTClassicDcBypassDifferential', 'SwaraXTScaleSequencerTests', 'SwaraXTSequenceNotificationTests',
)
EXACT = ('SwaraXTHostSrcExactParityTests', 'SwaraXTDspFxNativeExactParityTests',
         'SwaraXTDspFxIntegratedExactParityTests')
FLAGS = {
    'asan-ubsan': ('-fsanitize=address,undefined,vptr', '-fno-sanitize-recover=all', '-fno-omit-frame-pointer'),
    'tsan': ('-fsanitize=thread', '-fno-omit-frame-pointer'),
}
SANITIZER_MARKERS = {
    'asan': 'AddressSanitizer: heap-buffer-overflow',
    'ubsan': 'runtime error: signed integer overflow',
    'tsan': 'ThreadSanitizer: data race',
}
FORMAT_PATHS = {fmt: Path(fmt) / ('Swara XT' + suffix) for fmt, suffix in FORMATS.items()}
PLUGINVAL_SHA = '3c4c533bda0c5059eea3ddaea752d757ee2025041f0f47e6bcb0e87f6082b29f'
AU_PATH = Path('/Library/Audio/Plug-Ins/Components/Swara XT.component')
DIAGNOSTICS = ('AddressSanitizer:', 'UndefinedBehaviorSanitizer:', 'ThreadSanitizer:',
               'runtime error:', 'JUCE Assertion failure', 'Leaked objects detected:')


def output(*argv):
    return subprocess.check_output(argv, text=True, timeout=60).strip()


def ctest_results(path):
    results = {}
    for case in ET.parse(path).iter('testcase'):
        name = case.attrib['name']
        require(name not in results and case.get('status') == 'run'
                and all(case.find(tag) is None for tag in ('failure', 'error', 'skipped')),
                'CTest case failed, skipped or repeated: ' + name)
        results[name] = 'PASS'
    return results


def bundle_inventory(directory, version, arches, *, profile='Release'):
    checked = {}
    inventory = {}
    for fmt, path in FORMAT_PATHS.items():
        bundle = directory / path
        checked[fmt] = check_bundle(bundle, version, arches, profile=profile)
        subprocess.run(['codesign', '--verify', '--deep', '--strict', bundle], check=True, timeout=60)
        require('Signature=adhoc' in subprocess.check_output(['codesign', '-dv', bundle],
                stderr=subprocess.STDOUT, text=True, timeout=30), 'Universal evidence must use ad-hoc sealing')
        inventory[fmt] = files_manifest(bundle)
    return checked, inventory


class Campaign:
    def __init__(self, args):
        self.args = args
        require(platform.system() == 'Darwin' and platform.machine() == args.arch,
                'Requested native macOS architecture is required')
        translated = subprocess.run(['sysctl', '-in', 'sysctl.proc_translated'],
                                    text=True, capture_output=True, timeout=30)
        require(translated.stdout.strip() != '1', 'A translated runner is not native')
        self.root = hosted_root(args.root, SOURCE)
        self.root.mkdir()
        self.build = self.root / 'build'
        self.env = dict(os.environ)
        self.report = {'decision': 'INCOMPLETE', 'source': admit(args.source_sha),
                       'stage': args.task, 'architecture': args.arch, 'profile': args.profile,
                       'run_id': os.environ['GITHUB_RUN_ID'], 'run_attempt': os.environ['GITHUB_RUN_ATTEMPT'],
                       'commands': {}}
        self.save()

    def save(self):
        (self.root / 'report.json').write_text(json.dumps(self.report, indent=2) + '\n')

    def command(self, name, argv, *, expected=0, login=False, timeout=1800):
        argv = list(map(str, argv))
        log = self.root / (name + '.log')
        print('START', name, flush=True)
        if login:
            code = run_login(argv, log, self.root, timeout, self.env)
        else:
            with log.open('x') as stream:
                code = run_process(argv, cwd=self.root, env=self.env, stdout=stream, timeout=timeout)
        cleanup = getattr(code, 'cleanup', None)
        self.report['commands'][name] = {'exit_code': int(code), 'argv': argv, 'cleanup': cleanup}
        self.save()
        print('END', name, code, flush=True)
        require(cleanup is None or cleanup['success'], 'Owned process cleanup failed: ' + name)
        if expected is not None and code != expected:
            if name == 'ctest' and (self.root / 'ctest.xml').is_file():
                for case in ET.parse(self.root / 'ctest.xml').iter('testcase'):
                    if case.get('status') != 'run' or case.find('failure') is not None:
                        print('Failed CTest case:', case.get('name'), flush=True)
            print(log.read_text(errors='replace')[-10000:], flush=True)
            raise RuntimeError('Command failed: ' + name)
        return code

    def prepare(self):
        xcode = output('xcodebuild', '-version').splitlines()
        sdk = output('xcrun', '--sdk', 'macosx', '--show-sdk-version')
        macos = output('sw_vers', '-productVersion')
        clang = output('xcrun', 'clang++', '--version')
        require(macos.startswith('15.') and xcode == ['Xcode 16.4', 'Build version 16F6'] and sdk == '15.5'
                and 'Apple clang version 17.0.0' in clang, 'Unexpected macOS, Xcode, SDK or Apple Clang identity')
        self.report['toolchain'] = {'macos': macos, 'xcode': xcode, 'sdk': sdk,
                                    'compiler': clang, 'runner_image': os.environ.get('ImageVersion')}
        for tool, wheel, binary in (('cmake', '3.31.6', 'cmake version 3.31.6'),
                                    ('ninja', '1.11.1.4', '1.11.1.git.kitware.jobserver-1')):
            actual = output(tool, '--version').splitlines()[0]
            require(installed_version(tool) == wheel and actual == binary, 'Unexpected build frontend: ' + tool)
            self.report['toolchain'][tool] = {'wheel': wheel, 'executable_version': actual}
        require(platform.python_version_tuple()[:2] == ('3', '12'), 'Python 3.12 required')
        self.report['toolchain']['python'] = platform.python_version()
        self.command('checkout-shruthi', ['git', '-C', SOURCE, 'submodule', 'update', '--init', 'third_party/shruthi-1'])
        shruthi = SOURCE / 'third_party/shruthi-1'
        self.command('checkout-avrlib', ['git', '-C', shruthi, '-c',
                     'submodule.avrlib.url=https://github.com/pichenettes/avril.git',
                     'submodule', 'update', '--init', 'avrlib'])
        require(git(shruthi, 'rev-parse', 'HEAD') == SHRUTHI_SHA
                and git(shruthi / 'avrlib', 'rev-parse', 'HEAD') == AVRLIB_SHA, 'Unexpected nested source pin')
        juce = self.root / 'JUCE'
        self.command('checkout-juce', ['git', 'clone', '--branch', '9.0.1', '--depth', '1',
                     'https://github.com/juce-framework/JUCE.git', juce])
        require(git(juce, 'rev-parse', 'HEAD') == JUCE_SHA and not git(juce, 'status', '--porcelain'),
                'Unexpected JUCE revision')
        self.juce = juce

    def configure(self, tests, universal=False):
        profile = self.args.profile
        flags = FLAGS.get(profile, ())
        self.config = 'Debug' if profile == 'Debug' else 'Release'
        toggle = 'ON' if tests else 'OFF'
        self.command('configure', ['cmake', '-S', SOURCE, '-B', self.build, '-G', 'Ninja',
                     '-DCMAKE_BUILD_TYPE=' + self.config, '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
                     '-DCMAKE_OSX_ARCHITECTURES=' + ('x86_64;arm64' if universal else self.args.arch),
                     '-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0', '-DSWARAXT_JUCE_DIR=' + str(self.juce),
                     '-DSWARA_BUILD_STANDALONE=ON', '-DSWARA_BUILD_SKIN_EDITOR=OFF',
                     '-DSWARA_RATE_RESEARCH_VARIANT=D', '-DSWARA_HD_RESEARCH_PLUGIN=OFF',
                     '-DSWARA_HOST_GROOVE_RESEARCH_PLUGIN=OFF', '-DSWARA_LIFECYCLE_RESEARCH_PLUGIN=OFF',
                     '-DSWARA_BUILD_TESTS=' + toggle, '-DSWARAXT_SHARE_TEST_JUCE:BOOL=' + toggle,
                     '-DSWARAXT_SHARE_TEST_PRODUCTION:BOOL=' + toggle,
                     *('-DCMAKE_' + language + '_FLAGS=' + ' '.join(flags)
                       for language in ('C', 'CXX', 'OBJC', 'OBJCXX'))])
        listing = self.build / 'compile_commands.json'
        commands = json.loads(listing.read_text())
        wrappers = {}
        for module in ('juce_audio_utils.mm', 'juce_audio_processors.mm', 'juce_audio_basics.mm'):
            paths = {Path(item['file']).resolve() for item in commands if Path(item['file']).name == module}
            require(paths and all(path.is_relative_to(self.build / 'generated') for path in paths),
                    'Apple compile did not use the build-local wrapper: ' + module)
            wrappers[module] = sorted(str(path.relative_to(self.build)) for path in paths)
        production = [item for item in commands if Path(item['file']).is_relative_to(SOURCE / 'Source')]
        require(len(production) > 10, 'Production compile inventory missing')
        if flags:
            for item in commands:
                require(set(flags) <= set(shlex.split(item['command'])), 'Uninstrumented object: ' + item['file'])
            instrumentation = [
                {'path': Path(item['file']).relative_to(SOURCE).as_posix(),
                 'flags': [flag for flag in flags if flag in shlex.split(item['command'])]}
                for item in production
            ]
            (self.root / 'instrumentation.json').write_text(json.dumps(instrumentation) + '\n')
        self.report['compiled_wrappers'] = wrappers
        self.report['compile_audit'] = {'commands': len(commands), 'production': len(production),
                                        'sha256': digest(listing), 'sanitizer_flags': list(flags)}
        self.save()

    def compile(self, *targets):
        self.command('build-' + targets[0], ['cmake', '--build', self.build, '--parallel', '2',
                     '--target', *targets], timeout=12600)

    def products(self):
        return self.build / 'SwaraXT_artefacts' / self.config

    def seal(self, directory, arches):
        for fmt, path in FORMAT_PATHS.items():
            self.command('seal-' + fmt, ['codesign', '--force', '--sign', '-', '--timestamp=none', directory / path])
        return bundle_inventory(directory, self.report['source']['version'], arches, profile=self.args.profile)

    def universal(self):
        self.configure(False, universal=True)
        self.compile('SwaraXT_AU', 'SwaraXT_VST3', 'SwaraXT_Standalone')
        directory = self.products()
        self.report['bundles'], self.report['files'] = self.seal(directory, ARCHES)
        archive = self.root / 'universal-bundles.tar.gz'
        with tarfile.open(archive, 'w:gz') as stream:
            for path in FORMAT_PATHS.values():
                stream.add(directory / path, arcname=path.as_posix())
        self.report['archive_sha256'] = digest(archive)

    def load_universal(self):
        candidates = sorted(self.args.candidate.glob('*/report.json'))
        valid = []
        for report_path in candidates:
            data = json.loads(report_path.read_text())
            if (data.get('stage') == 'universal' and data.get('source') == self.report['source']
                    and data.get('run_id') == self.report['run_id']):
                valid.append((int(data['run_attempt']), report_path, data))
        require(valid, 'Universal build evidence missing')
        attempt, report_path, report = max(valid)
        require(attempt <= int(self.report['run_attempt']) and report['decision'] == 'PASS',
                'Universal artifact does not belong to a passing run attempt')
        archive = report_path.parent / 'universal-bundles.tar.gz'
        require(digest(archive) == report['archive_sha256'], 'Universal archive checksum mismatch')
        directory = self.root / 'universal'
        safe_extract_tar(archive, directory)
        checked, inventory = bundle_inventory(directory, self.report['source']['version'], ARCHES)
        require(checked == report['bundles'] and inventory == report['files'], 'Universal file inventory mismatch')
        self.report['archive_sha256'] = report['archive_sha256']
        self.report['verified_universal_bundles'] = checked
        return directory

    def sanitizer_controls(self):
        samples = {
            'asan-ubsan': (
                ('asan', '#include <cstdlib>\nint main(int n,char**){auto*p=(volatile int*)malloc(sizeof(int));p[n+3]=9;free((void*)p);}'),
                ('ubsan', '#include <climits>\nint main(int n,char**){volatile int a=INT_MAX;return a+n;}'),
            ),
            'tsan': (('tsan', '#include <thread>\nint x; void f(){for(int i=0;i<100000;++i)++x;} int main(){std::thread a(f),b(f);a.join();b.join();}'),),
        }
        profile = self.args.profile
        self.env.update(ASAN_OPTIONS='detect_leaks=0:halt_on_error=1:abort_on_error=1',
                        UBSAN_OPTIONS='halt_on_error=1:print_stacktrace=1',
                        TSAN_OPTIONS='halt_on_error=1:abort_on_error=1')
        for label, code in samples[profile]:
            source = self.root / (label + '-negative.cpp')
            source.write_text(code + '\n')
            binary = self.root / (label + '-negative')
            self.command(label + '-control-build', ['xcrun', 'clang++', '-std=c++17', '-O1', '-g',
                         *FLAGS[profile], source, '-o', binary])
            # A missing or mismatched runtime should fail before the full native build.
            commands = output('otool', '-arch', self.args.arch, '-l', binary)
            check_linkage(binary, self.args.arch, commands, profile)
            name = label + '-negative-control'
            status = self.command(name, [binary], expected=None)
            require(status != 0 and SANITIZER_MARKERS[label] in (self.root / (name + '.log')).read_text(),
                    'Sanitizer sensitivity control failed: ' + label)
        self.report['sanitizer_controls'] = 'PASS'
        self.save()

    def host(self):
        path = self.build / 'Tests/Apple/SwaraXTApplePluginHost_artefacts' / self.config / 'SwaraXTApplePluginHost'
        require(output('lipo', '-archs', path) == self.args.arch, 'Native host architecture differs')
        commands = output('otool', '-arch', self.args.arch, '-l', path)
        runtime = check_linkage(path, self.args.arch, commands, self.args.profile)
        if runtime:
            self.report['host_runtime'] = runtime
        return path

    def validators(self, fmt, bundle):
        if fmt == 'AU':
            self.command('auval', ['auval', '-v', 'aumu', 'SwXT', 'MnTr', '-strict', '-r', '2'],
                         login=True, timeout=900)
            require('AU VALIDATION SUCCEEDED' in (self.root / 'auval.log').read_text(),
                    'Missing successful AU validation result')
        if not (self.root / 'pluginval-tool').exists():
            archive = self.root / 'pluginval.zip'
            self.command('download-pluginval', ['curl', '--disable', '--fail', '--location',
                         '--silent', '--show-error', '--proto', '=https', '--proto-redir', '=https',
                         '--max-time', '180', '--output', archive, '--',
                         'https://github.com/Tracktion/pluginval/releases/download/v1.0.4/pluginval_macOS.zip'])
            require(digest(archive) == PLUGINVAL_SHA, 'External pluginval checksum changed')
            safe_extract_zip(archive, self.root / 'pluginval-tool')
        app = self.root / 'pluginval-tool/pluginval.app'
        binary = app / 'Contents/MacOS/pluginval'
        require(self.args.arch in output('lipo', '-archs', binary).split(), 'pluginval missing native architecture')
        name = 'pluginval-' + fmt
        self.command(name, [binary, '--strictness-level', '10', '--repeat', '2', '--timeout-ms', '120000',
                     '--randomise', '--verbose', '--random-seed', '0x53776172', '--output-dir',
                     self.root / name, '--validate', bundle], login=True, timeout=1800)
        require(pluginval_passed(self.root, name), 'Incomplete strictness-10 pluginval results: ' + fmt)
        if fmt == 'VST3':
            sdk = self.root / 'vst3sdk'
            self.command('clone-sdk', ['git', 'clone', '--filter=blob:none', '--no-checkout',
                         'https://github.com/steinbergmedia/vst3sdk.git', sdk])
            self.command('checkout-sdk', ['git', '-C', sdk, 'checkout', '--detach', SDK_SHA])
            require(git(sdk, 'rev-parse', 'HEAD') == SDK_SHA, 'Steinberg SDK revision differs')
            self.command('sdk-submodules', ['git', '-C', sdk, 'submodule', 'update', '--init', '--recursive',
                         'base', 'cmake', 'pluginterfaces', 'public.sdk'])
            project = self.root / 'validator-project'
            project.mkdir()
            shutil.copyfile(SOURCE / 'Tests/Apple/Validator.cmake', project / 'CMakeLists.txt')
            build = self.root / 'validator-build'
            self.command('configure-validator', ['cmake', '-S', project, '-B', build, '-G', 'Ninja',
                         '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_OSX_ARCHITECTURES=' + self.args.arch,
                         '-DCMAKE_OSX_DEPLOYMENT_TARGET=11.0', '-DSWARAXT_SDK_ROOT=' + str(sdk)])
            self.command('build-validator', ['cmake', '--build', build, '--target', 'validator', '--parallel', '2'])
            validator = build / 'bin/Release/validator'
            require(output('lipo', '-archs', validator) == self.args.arch, 'Steinberg validator is not native')
            self.command('validator-selftest', [validator, '-selftest'])
            self.command('validator-extensive', [validator, '-e', bundle], timeout=1800)

    def run_hosts(self, directory, external=False):
        host = self.host()
        src = directory / FORMAT_PATHS['AU']
        require(src.resolve().is_relative_to(self.root), 'AU must be staged inside the owned runner directory')
        require(not AU_PATH.parent.is_symlink() and not AU_PATH.exists() and not AU_PATH.is_symlink(),
                'Refusing to overwrite an installed Audio Unit')
        for path in (Path.home() / 'Library/Audio/Plug-Ins/Components', AU_PATH.parent):
            require(not path.is_symlink() and not (path / AU_PATH.name).exists(), 'Plugin destination is already occupied')
        self.command('ensure-au-folder', ['sudo', '-n', '/bin/mkdir', '-p', AU_PATH.parent])
        self.command('reserve-au', ['sudo', '-n', '/bin/mkdir', AU_PATH])
        inode = AU_PATH.stat().st_ino
        try:
            self.command('install-owned-au', ['sudo', '-n', '/usr/bin/ditto', src, AU_PATH])
            require(files_manifest(src) == files_manifest(AU_PATH), 'Runner AU copy changed')
            code = self.command('refresh-au', ['/usr/bin/killall', '-u', output('id', '-un'),
                                'AudioComponentRegistrar'], expected=None)
            require(code in (0, 1), 'Audio Component registration refresh failed')
            for attempt in range(16):
                name = 'au-discovery-' + str(attempt)
                code = self.command(name, [host, 'AU', AU_PATH, '--discover-only'], expected=None, login=True, timeout=120)
                lines = (self.root / (name + '.log')).read_text(errors='replace').splitlines()
                require(not any(marker in line for line in lines for marker in DIAGNOSTICS),
                        'AU discovery emitted a diagnostic')
                if code == 0 and lines.count('AU_DISCOVERY_EXACT_PASS') == 1:
                    break
                require(code == 2 and lines.count('AU_DISCOVERY_PENDING') == 1, 'AU discovery failed')
                time.sleep(2)
            else:
                raise RuntimeError('Native AU registration timed out')
            for fmt, bundle in (('AU', AU_PATH), ('VST3', directory / FORMAT_PATHS['VST3'])):
                name = 'actual-' + fmt
                self.command(name, [host, fmt, bundle, self.root / (fmt + '-editor.png')], login=True, timeout=900)
                verify_actual_host_output((self.root / (name + '.log')).read_text(errors='replace'))
                if external:
                    self.validators(fmt, bundle)
        finally:
            require(not AU_PATH.is_symlink() and AU_PATH.stat().st_ino == inode, 'Owned AU was replaced')
            self.command('cleanup-owned-au', ['sudo', '-n', '/bin/rm', '-rf', '--', AU_PATH])
            require(not AU_PATH.exists(), 'Owned AU remains after cleanup')
        self.report['actual_hosts'] = {'AU': 'PASS', 'VST3': 'PASS'}

    def native_tests(self, focused):
        flags = FLAGS.get(self.args.profile)
        if flags:
            self.sanitizer_controls()
        self.configure(True)
        if focused:
            shared = {
                'SwaraXTStartupShowcaseTests': 'SwaraXTGuiIndexLayoutTests',
                'SwaraXTStartupShowcaseTeardownTests': 'SwaraXTGuiIndexLayoutTests',
                'SwaraXTStartupShowcaseAuTests': 'SwaraXTGuiIndexLayoutTests',
                'SwaraXTStartupShowcaseStandaloneTests': 'SwaraXTGuiIndexLayoutTests',
                'SwaraXTStartupShowcaseScannerTests': 'SwaraXTGuiIndexLayoutTests',
                'SwaraXTSequencerMidi-post-render': 'SwaraXTSequencerMidiTests',
                'SwaraXTStandaloneMidiLifecycle': 'SwaraXTMidiLifecycleTests',
            }
            targets = sorted({shared.get(name, name) for name in FOCUSED})
        else:
            targets = ['SwaraXTQualificationTests']
        if self.args.profile == 'Release':
            targets.extend(('SwaraXTClassicMatrixCapture', 'SwaraXTApplePublicContract'))
        if flags:
            targets.extend(('SwaraXTApplePluginHost', 'SwaraXT_AU', 'SwaraXT_VST3', 'SwaraXT_Standalone'))
        self.compile(*targets)
        if flags:
            # Check the instrumented products before spending hours on CTest.
            self.report['native_bundles'], _ = self.seal(self.products(), (self.args.arch,))
            self.save()
        listing = json.loads(output('ctest', '--test-dir', self.build, '--show-only=json-v1'))
        cases = {test['name'] for test in listing['tests']}
        require(set(FOCUSED) <= cases and len(cases) > 100, 'Incomplete public test inventory')
        require(not any(prop['name'] == 'DISABLED' and prop['value']
                        for test in listing['tests'] for prop in test['properties']), 'Disabled CTest case')
        selected = sorted(FOCUSED if focused else cases)
        (self.root / 'ctest-inventory.json').write_text(json.dumps({'all': sorted(cases), 'selected': selected}) + '\n')
        junit = self.root / 'ctest.xml'
        expression = '^(' + '|'.join(map(re.escape, selected)) + ')$'
        self.command('ctest', ['ctest', '--test-dir', self.build, '--no-tests=error', '--output-on-failure',
                     '--test-output-size-failed', '16777216',
                     '--parallel', '1', '--output-junit', junit, '-R', expression],
                     login=True, timeout=16200)
        passed = ctest_results(junit)
        require(set(passed) == set(selected), 'CTest ran a different selection')
        for name in EXACT:
            require(passed.get(name) == 'PASS', 'Missing immutable public reference check: ' + name)
        if flags:
            self.run_hosts(self.products())
        if self.args.profile == 'Release':
            capture = self.build / 'Tests/SwaraXTClassicMatrixCapture_artefacts/Release/SwaraXTClassicMatrixCapture'
            contract = self.build / 'Tests/SwaraXTApplePublicContract_artefacts/Release/SwaraXTApplePublicContract'
            for name in ('classic-first', 'classic-second'):
                self.command(name, [capture, self.root / (name + '.bin')], timeout=1800)
            self.command('public-contract', [contract])
            self.report['public_reference'] = verify_capture(
                self.root / 'classic-first.bin', self.root / 'classic-second.bin', self.root / 'public-contract.log')

    def execute(self):
        try:
            self.prepare()
            if self.args.task == 'preflight':
                self.configure(False)
            elif self.args.task == 'universal':
                self.universal()
            elif self.args.task == 'smoke':
                self.configure(True)
                self.compile('SwaraXTApplePluginHost')
                self.run_hosts(self.load_universal(), external=True)
            else:
                self.native_tests(self.args.task == 'focused')
            require(not git(self.juce, 'status', '--porcelain'), 'Pinned upstream JUCE was modified')
            self.report['decision'] = 'PASS'
        except BaseException as error:
            self.report['decision'] = 'FAIL'
            self.report['error'] = str(error)
            raise
        finally:
            self.save()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('task', choices=('preflight', 'universal', 'smoke', 'focused', 'full'))
    parser.add_argument('--arch', choices=ARCHES, required=True)
    parser.add_argument('--profile', choices=PROFILES, default='Release')
    parser.add_argument('--source-sha', required=True)
    parser.add_argument('--root', type=Path, required=True)
    parser.add_argument('--candidate', type=Path)
    args = parser.parse_args()
    require((args.candidate is not None) == (args.task == 'smoke'), 'Smoke must take the Universal evidence')
    require(args.task == 'full' or args.profile == 'Release', 'Unexpected profile for this scope')
    require(args.task != 'universal' or args.arch == 'x86_64', 'Universal job uses the Intel runner')

    def stop(signum, _frame):
        raise SystemExit(128 + signum)

    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGINT, stop)
    Campaign(args).execute()


if __name__ == '__main__':
    main()
