# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Package a sealed public Universal build for local QA."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import stat
import subprocess
import tarfile
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from policy import (ARCHES, AVRLIB_SHA, FORMATS, JUCE_SHA, SHRUTHI_SHA, SOURCE,
                    admit, check_bundle, digest, files_manifest, git, require, revision)


def run(*args):
    subprocess.run(args, check=True, timeout=600)


def inventory(root):
    return {path.relative_to(root).as_posix(): (stat.S_IMODE(path.stat().st_mode),
                                                digest(path) if path.is_file() else None)
            for path in (root, *root.rglob('*'))}


def normalize(root):
    for path in (root, *root.rglob('*')):
        require(not path.is_symlink(), 'Unexpected QA payload link')
        path.chmod(0o755 if path.is_dir() or path.stat().st_mode & stat.S_IXUSR else 0o644)


def source_member_names(directory, sha, archive_root):
    tree = subprocess.check_output(
        ['git', '-C', directory, 'ls-tree', '--full-tree', '-r', '-t', '--name-only', '-z', sha],
        timeout=60,
    )
    names = {}
    for entry in tree.split(b'\0')[:-1]:
        name = os.fsdecode(entry)
        if ('\\' in name or ':' in name or any(ord(char) < 32 for char in name)
                or any(part in ('', '.', '..') or part.endswith((' ', '.')) for part in name.split('/'))):
            raise RuntimeError('Unsafe path in the pinned source tree')
        names[name] = f'{archive_root}/{name}'
    return names


def copy_source_members(exported, archive, names, written):
    for member in exported:
        # The Git tree supplies the output name. The input archive supplies the
        # bytes, but cannot supply an output path or carry PAX headers forward.
        output_name = names.get(member.name)
        if output_name is None or output_name in written or member.type not in (tarfile.REGTYPE, tarfile.DIRTYPE):
            raise RuntimeError('Unexpected Git archive entry')
        written.add(output_name)
        output = tarfile.TarInfo(output_name)
        output.type = member.type
        output.mode = 0o755 if member.isdir() or member.mode & stat.S_IXUSR else 0o644
        output.mtime = member.mtime
        if member.isfile():
            output.size = member.size
            with exported.extractfile(member) as content:
                archive.addfile(output, content)
        else:
            archive.addfile(output)


def source_archive(destination, source_sha, juce, prefix):
    require(re.fullmatch(r'SwaraXT-source-[0-9]+[.][0-9]+[.][0-9]+', prefix), 'Invalid source archive root')
    shruthi = SOURCE / 'third_party/shruthi-1'
    inputs = ((SOURCE, revision(source_sha), prefix),
              (juce, JUCE_SHA, f'{prefix}/third_party/JUCE'),
              (shruthi, SHRUTHI_SHA, f'{prefix}/third_party/shruthi-1'),
              (shruthi / 'avrlib', AVRLIB_SHA, f'{prefix}/third_party/shruthi-1/avrlib'))
    written = set()
    with tempfile.TemporaryDirectory(dir=destination.parent) as temporary:
        candidate = Path(temporary) / 'source.tar.gz'
        with tarfile.open(candidate, 'w:gz') as archive:
            for directory, sha, archive_root in inputs:
                require(git(directory, 'rev-parse', '--show-toplevel') == str(directory.resolve())
                        and git(directory, 'rev-parse', 'HEAD') == sha, 'Corresponding source pin mismatch')
                names = source_member_names(directory, sha, archive_root)
                with tempfile.TemporaryFile() as staging:
                    subprocess.run(['git', '-C', directory, 'archive', '--format=tar', sha],
                                   stdout=staging, check=True, timeout=300)
                    staging.seek(0)
                    with tarfile.open(fileobj=staging) as exported:
                        copy_source_members(exported, archive, names, written)
        candidate.replace(destination)


def package(args):
    import platform
    require(platform.system() == 'Darwin', 'QA packaging requires native macOS tools')
    identity = admit(args.source_sha)
    report = json.loads(args.report.read_text())
    require(report['source'] == identity and report['stage'] == 'universal' and report['decision'] == 'PASS',
            'Universal build provenance mismatch')
    version = identity['version']
    paths = {fmt: Path(fmt) / ('Swara XT' + suffix) for fmt, suffix in FORMATS.items()}
    for fmt, path in paths.items():
        bundle = args.bundles / path
        require(files_manifest(bundle) == report['files'][fmt]
                and check_bundle(bundle, version, ARCHES) == report['bundles'][fmt],
                'Qualified bundle inventory differs: ' + fmt)
        info = subprocess.check_output(['codesign', '-dv', bundle], stderr=subprocess.STDOUT, text=True, timeout=30)
        require('Signature=adhoc' in info, 'QA packaging requires ad-hoc sealed bundles')
        run('codesign', '--verify', '--deep', '--strict', bundle)
    output = args.output.resolve()
    require(not args.output.is_symlink() and not output.is_relative_to(args.bundles.resolve()),
            'Choose a new output directory outside the Universal bundles')
    output.mkdir()
    basename = f'SwaraXT-macOS-Universal-v{version}-QA'
    zip_path = output / (basename + '.zip')
    pkg_path = output / (basename + '.pkg')
    tar_path = output / (basename + '-corresponding-source.tar.gz')
    docs = {
        'README.txt': 'packaging/macos/README.txt', 'LICENSE.txt': 'LICENSE', 'COPYRIGHT.txt': 'COPYRIGHT',
        'THIRD_PARTY_NOTICES.md': 'THIRD_PARTY_NOTICES.md', 'BUILDING.md': 'BUILDING.md',
        'FONT_LICENSE.txt': 'resources/Fonts/OFL-1.1.txt', 'MIT_LICENSE.txt': 'third_party/fast_float/LICENSE-MIT',
        'PANEL_ARTWORK_ATTRIBUTION.md': 'resources/Skin/ATTRIBUTION.md',
        'PANEL_ARTWORK_LICENSE.txt': 'resources/Skin/CC-BY-SA-3.0.txt',
    }
    with tempfile.TemporaryDirectory() as temp:
        workspace = Path(temp)
        display = workspace / f'Swara XT {version} macOS QA'
        for path in paths.values():
            shutil.copytree(args.bundles / path, display / path)
        documentation = display / 'Documentation'
        documentation.mkdir()
        for name, origin in docs.items():
            shutil.copyfile(SOURCE / origin, documentation / name)
        (documentation / 'SOURCE.txt').write_text(
            f'Source revision: {args.source_sha}\n'
            f'https://github.com/montronedsp/SWARAXT/tree/{args.source_sha}\n'
            'Build with Ninja and set SWARAXT_JUCE_DIR to the archived third_party/JUCE.\n')
        normalize(display)
        run('ditto', '-c', '-k', '--norsrc', '--keepParent', display, zip_path)
        with zipfile.ZipFile(zip_path) as zipped:
            require(zipped.testzip() is None, 'ZIP CRC mismatch')
        roundtrip = workspace / 'zip'
        run('ditto', '-x', '-k', zip_path, roundtrip)
        require(inventory(display) == inventory(roundtrip / display.name), 'ZIP roundtrip mismatch')
        payload = workspace / 'payload'
        for fmt, target in (('AU', 'Components'), ('VST3', 'VST3')):
            shutil.copytree(display / paths[fmt], payload / 'Library/Audio/Plug-Ins' / target / paths[fmt].name)
        normalize(payload)
        receipt = 'com.MontroneDSP.SwaraXT.Plugins.qa.pkg'
        run('pkgbuild', '--root', payload, '--identifier', receipt,
            '--version', version, '--install-location', '/', '--ownership', 'recommended', pkg_path)
        expanded = workspace / 'expanded'
        run('pkgutil', '--expand-full', pkg_path, expanded)
        info = ET.parse(expanded / 'PackageInfo').getroot().attrib
        require(info['identifier'] == receipt and info['version'] == version
                and info['install-location'] == '/' and not (expanded / 'Scripts').exists(),
                'QA installer metadata mismatch')
        require(inventory(payload) == inventory(expanded / 'Payload'), 'QA installer payload mismatch')
        bom = subprocess.check_output(['lsbom', '-p', 'fmug', expanded / 'Bom'], text=True, timeout=30)
        recorded = {}
        for line in bom.splitlines():
            path, mode, owner, group = line.split('\t')
            require((owner, group) == ('0', '0'), 'QA installer ownership mismatch')
            recorded[path.removeprefix('./')] = stat.S_IMODE(int(mode, 8))
        require(recorded == {name: mode for name, (mode, _) in inventory(payload).items()},
                'QA installer BOM mode mismatch')
    source_archive(tar_path, args.source_sha, args.juce, 'SwaraXT-source-' + version)
    hashes = {path.name: digest(path) for path in (zip_path, pkg_path, tar_path)}
    manifest = {'status': 'ad-hoc Universal QA', 'source': identity, 'bundles': report['bundles'],
                'files': report['files'], 'sha256': hashes}
    (output / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
    (output / 'SHA256SUMS.txt').write_text(''.join(f'{sha}  {name}\n' for name, sha in hashes.items()))


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--source-sha', required=True)
    for argument in ('report', 'bundles', 'juce', 'output'):
        cli.add_argument('--' + argument, type=Path, required=True)
    package(cli.parse_args())
