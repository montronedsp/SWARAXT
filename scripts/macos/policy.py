# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fail-closed public CI ownership, archive and public-source boundaries."""
import hashlib
import json
import os
from pathlib import Path
from pathlib import PurePosixPath
import re
import subprocess
import tarfile
import zipfile

from processes import run_process, ProcessResult

REPOSITORY = 'montronedsp/SWARAXT'
JUCE_SHA = 'e18f7f506c0b96f2c738a0bcd7fe6467a5005ad8'
SHRUTHI_SHA = '56bfe78a27cd7430ab4531439d4efc2834353b17'
AVRLIB_SHA = 'af7266e5b48ae20c0f83d4352c75c1068545cffc'
SDK_SHA = '9fad9770f2ae8542ab1a548a68c1ad1ac690abe0'
FORMATS = {'AU': '.component', 'VST3': '.vst3', 'Standalone': '.app'}
ARCHES = ('arm64', 'x86_64')
PROFILES = ('Release', 'Debug', 'asan-ubsan', 'tsan')
SANITIZER_RUNTIMES = {
    'asan-ubsan': 'libclang_rt.asan_osx_dynamic.dylib',
    'tsan': 'libclang_rt.tsan_osx_dynamic.dylib',
}
VST3_CLASSES = {
    'Audio Module Class': 'ABCDEF019182FAEB4D6E547253775854',
    'Component Controller Class': 'ABCDEF011234ABCD4D6E547253775854',
}
SOURCE = Path(__file__).resolve().parents[2]


def git(source, *args):
    return subprocess.check_output(['git', '-C', source, *args], text=True, timeout=60).strip()


def product_version():
    cmake = (SOURCE / 'CMakeLists.txt').read_text()
    match = re.search(r'^project\(SwaraXT VERSION ([0-9]+[.][0-9]+[.][0-9]+) LANGUAGES ', cmake, re.M)
    require(match is not None, 'Public product version missing')
    return match[1]


def verify_vendor():
    root = SOURCE / 'third_party/fast_float'
    manifest = json.loads((root / 'UPSTREAM.json').read_text())
    require(manifest['commit'] == '05087a303dad9c98768b33c829d398223a649bc6'
            and manifest['selected_license'] == 'MIT', 'Unexpected vendor revision/license')
    require(files_manifest(root) == {**manifest['files'], 'UPSTREAM.json': digest(root / 'UPSTREAM.json')},
            'Vendored fast_float files differ from their admitted hashes')


def admit(source_sha):
    require(revision(source_sha) == git(SOURCE, 'rev-parse', 'HEAD'), 'Selected SHA differs from checkout')
    require(os.environ.get('GITHUB_SHA', source_sha) == source_sha, 'Selected SHA differs from run')
    require(not git(SOURCE, 'status', '--porcelain'), 'Qualification source must be clean')
    require(git(SOURCE, 'rev-parse', 'HEAD:third_party/shruthi-1') == SHRUTHI_SHA,
            'Shruthi gitlink differs from the admitted public pin')
    cmake = (SOURCE / 'CMakeLists.txt').read_text()
    require(all(line in cmake.splitlines() for line in (
        'set(SWARAXT_PRODUCT_NAME "Swara XT")', 'set(SWARAXT_PLUGIN_CODE SwXT)',
        'set(SWARAXT_BUNDLE_ID com.MontroneDSP.SwaraXT)',
        '    PLUGIN_MANUFACTURER_CODE MnTr',
    )), 'Public product identifiers changed')
    paths = git(SOURCE, 'ls-files', 'Source').splitlines()
    require(not any(re.search(r'/(?:[^/]*(?:DualSvf|YellowMagic|Clouds|Keygen|LicenseManager)[^/]*)$',
                              path, re.I) for path in paths), 'Pro-only production file found')
    verify_vendor()
    return {'version': product_version(), 'source_sha': source_sha,
            'source_tree': git(SOURCE, 'rev-parse', 'HEAD^{tree}'),
            'juce': JUCE_SHA, 'shruthi': SHRUTHI_SHA, 'avrlib': AVRLIB_SHA}


def require(condition, message='Qualification invariant failed'):
    if not condition:
        raise RuntimeError(message)


def digest(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def revision(value):
    require(isinstance(value, str) and re.fullmatch('[0-9a-f]{40}', value), 'An exact commit SHA is required')
    return value


def owned_path(path, root):
    raw_root, raw_path = Path(root).absolute(), Path(path).absolute()
    root = raw_root.resolve()
    if raw_path.is_relative_to(raw_root):
        relative = raw_path.relative_to(raw_root)
    elif raw_path.is_relative_to(root):
        relative = raw_path.relative_to(root)
    else:
        raise RuntimeError('Path is outside its owned root')
    require(relative.parts and '..' not in relative.parts, 'Owned path must be strictly below its root')
    current = root
    for part in relative.parts:
        current = current / part
        require(not current.is_symlink(), 'Symlink in owned path')
    resolved = current.resolve()
    require(resolved != root and resolved.is_relative_to(root), 'Path is outside its owned root')
    return resolved


def hosted_root(root, source=None):
    require(os.environ.get('GITHUB_ACTIONS') == 'true', 'GitHub Actions is required')
    require(os.environ.get('GITHUB_REPOSITORY') == REPOSITORY, 'Public SWARA XT workflow required')
    require(os.environ.get('SWARAXT_REPOSITORY_PRIVATE') == 'false', 'Public repository required')
    require(os.environ.get('RUNNER_ENVIRONMENT') == 'github-hosted', 'Ephemeral GitHub-hosted runner required')
    root = owned_path(root, os.environ['RUNNER_TEMP'])
    if source is not None:
        source = Path(source).resolve()
        require(not root.is_relative_to(source) and not source.is_relative_to(root), 'Source and generated files must be separate')
    return root



def files_manifest(root):
    root = Path(root).resolve()
    result = {}
    for path in sorted(root.rglob('*')):
        require(not path.is_symlink(), 'Candidate symlinks are not accepted')
        if path.is_file() and path.relative_to(root).as_posix() != 'provenance.json':
            result[path.relative_to(root).as_posix()] = digest(path)
    return result


def safe_extract_tar(archive, destination):
    destination = Path(destination)
    require(not destination.exists() and not destination.is_symlink(), 'Extraction destination must be new')
    with tarfile.open(archive, 'r:gz') as stream:
        members = stream.getmembers()
        require(bool(members) and len(members) < 10000, 'Invalid candidate archive inventory')
        total = 0
        names = set()
        for member in members:
            require(str(PurePosixPath(member.name)) == member.name.rstrip('/'), 'Noncanonical archive member')
            require(member.name not in names, 'Duplicate archive member')
            names.add(member.name)
            require(member.name.split('/', 1)[0] in FORMATS, 'Unexpected candidate archive root')
            require('\\' not in member.name and member.name.split('/').count('..') == 0, 'Unsafe archive path')
            require(member.isdir() or member.isfile(), 'Archive links and special files are forbidden')
            require((destination / member.name).resolve().is_relative_to(destination.resolve()), 'Archive path escapes extraction root')
            total += member.size
        require(total < 2 * 1024**3, 'Candidate archive exceeds size budget')
        destination.mkdir(mode=0o700)
        stream.extractall(destination, members=members, filter='data')


def safe_extract_zip(archive, destination):
    destination = Path(destination)
    require(not destination.exists(), 'Tool extraction destination must be new')
    with zipfile.ZipFile(archive) as stream:
        names = set()
        total = 0
        for item in stream.infolist():
            require(str(PurePosixPath(item.filename)) == item.filename.rstrip('/'), 'Noncanonical tool archive member')
            require(item.filename not in names, 'Duplicate tool archive member')
            names.add(item.filename)
            require('\\' not in item.filename and (destination / item.filename).resolve().is_relative_to(destination.resolve()), 'Unsafe tool archive path')
            kind = (item.external_attr >> 16) & 0o170000
            require(kind in (0, 0o040000, 0o100000), 'Tool archive links and special files forbidden')
            total += item.file_size
        require(total < 2 * 1024**3, 'Tool archive exceeds size budget')
        destination.mkdir(mode=0o700)
        stream.extractall(destination)
        for item in stream.infolist():
            path = destination / item.filename
            if path.is_file():
                path.chmod(0o755 if (item.external_attr >> 16) & 0o111 else 0o644)


def verify_actual_host_output(output):
    latency = re.findall(r'^Variant D latency: (\d+) Hz, (\d+) samples$', output, re.M)
    require(latency == [('44100', '16'), ('48000', '18'), ('96000', '35')],
            'Missing or incorrect native Variant D latency reports')
    require('PASS: actual plugin two-instance audio/editor/state/reopen lifecycle' in output,
            'Actual native plugin lifecycle incomplete')
    require(not any(marker in output for marker in ('FAIL:', 'Sanitizer:', 'runtime error:',
                                                      'JUCE Assertion failure', 'Leaked objects detected:')),
            'Actual host runtime diagnostic')


def check_linkage(executable, arch, commands, profile):
    """Only native sanitizer jobs may load the selected Apple Clang runtime."""
    require(profile in PROFILES, 'Unknown linkage profile')
    links = subprocess.check_output(['otool', '-arch', arch, '-L', executable], text=True, timeout=30)
    dependencies = [line.strip().split(' (compatibility version ', 1)[0] for line in links.splitlines()[1:]]
    external = [name for name in dependencies if not name.startswith(('/usr/lib/', '/System/Library/'))]
    runtime = SANITIZER_RUNTIMES.get(profile)
    if runtime is None:
        require(not external, 'Unexpected non-system dependency: ' + ', '.join(external))
        return

    require(external == ['@rpath/' + runtime], 'Unexpected sanitizer dependencies: ' + ', '.join(external))
    resource = subprocess.check_output(['xcrun', 'clang++', '-print-resource-dir'], text=True, timeout=30)
    directory = Path(resource.strip()) / 'lib/darwin'
    paths = re.findall(r'cmd LC_RPATH\s+cmdsize \d+\s+path (.+?) \(offset \d+\)', commands)
    require(directory.is_absolute() and str(directory) in paths
            and set(paths) <= {str(directory), '@executable_path'}, 'Unexpected sanitizer runtime search path')
    library = directory / runtime
    require(library.is_file(), 'Missing Apple Clang sanitizer runtime')
    slices = subprocess.check_output(['lipo', '-archs', library], text=True, timeout=30).split()
    require(arch in slices, 'Sanitizer runtime does not support ' + arch)
    return runtime


def check_bundle(bundle, version, architectures, *, profile='Release'):
    import plistlib
    bundle = Path(bundle)
    require(not bundle.is_symlink(), 'Plugin bundle cannot be linked')
    files_manifest(bundle)
    info = plistlib.loads((bundle / 'Contents/Info.plist').read_bytes())
    identifier = info['CFBundleIdentifier']
    suffix = bundle.suffix
    require(info['CFBundleName'] == info['CFBundleExecutable'] == 'Swara XT',
            'Unexpected public product display name')
    require(suffix in ('.component', '.vst3', '.app') and identifier == 'com.MontroneDSP.SwaraXT',
            'Unexpected plugin identifier')
    require(info['CFBundleShortVersionString'] == version and info['CFBundleVersion'] == version, 'Inconsistent bundle/product version')
    name = info['CFBundleExecutable']
    require(Path(name).name == name and name not in ('', '.', '..'), 'Invalid bundle executable name')
    executable = owned_path(bundle / 'Contents/MacOS' / name, bundle)
    arches = subprocess.check_output(['lipo', '-archs', executable], text=True, timeout=30).split()
    require(set(arches) == set(architectures), 'Incorrect executable architecture slices')
    require(profile not in SANITIZER_RUNTIMES or len(arches) == 1, 'Sanitizer bundles must be native')
    deployment = {}
    for arch in arches:
        commands = subprocess.check_output(['otool','-arch',arch,'-l',executable], text=True, timeout=30)
        values = re.findall(r'^\s*minos (\d+(?:\.\d+)+)$', commands, re.M) or re.findall(
            r'cmd LC_VERSION_MIN_MACOSX\s+cmdsize \d+\s+version (\d+(?:\.\d+)+)', commands)
        require(len(values)==1 and tuple(map(int,values[0].split('.'))) in ((11,0),(11,0,0)),
                'Unexpected Mach-O minimum deployment target for '+arch)
        deployment[arch] = values[0]
        check_linkage(executable, arch, commands, profile)
    if suffix == '.component':
        units = info.get('AudioComponents', [])
        require(len(units) == 1 and all(units[0].get(k) == v for k, v in
                [('type', 'aumu'), ('subtype', 'SwXT'), ('manufacturer', 'MnTr')]) and units[0]['version'] == int.from_bytes(bytes(map(int, version.split('.'))), 'big'), 'Unexpected AU identity')
    elif suffix == '.vst3':
        # JUCE 9.0.1 writes this manifest with trailing commas.
        module = owned_path(bundle / 'Contents/Resources/moduleinfo.json', bundle).read_text()
        entries = json.loads(re.sub(r',(?=\s*[}\]])', '', module))['Classes']
        require(len(entries) == len(VST3_CLASSES)
                and {entry['Category']: entry['CID'] for entry in entries} == VST3_CLASSES
                and all(entry['Version'] == version for entry in entries), 'Unexpected VST3 class identity')
    metadata = {'architectures': sorted(arches), 'executable_sha256': digest(executable),
                'bundle_identifier': identifier, 'version': version, 'minimum_macos': deployment}
    if profile in SANITIZER_RUNTIMES:
        metadata['sanitizer_runtime'] = SANITIZER_RUNTIMES[profile]
    return metadata
