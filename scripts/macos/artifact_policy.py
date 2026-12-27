# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reject credential-bearing files and paths outside the owned upload directory."""
import argparse
import glob
import os
from pathlib import Path
import re
import subprocess
import tarfile
import zipfile

DENIED = re.compile(r'(^|/)(\.env(?:\.|$)|AuthKey[^/]*\.p8$|[^/]+\.(?:p8|p12|pfx|keychain(?:-db)?|pem)$|.*(?:\.bash_history|\.zsh_history)$)', re.I)
SECRET = re.compile(rb'-----BEGIN (?:[A-Z0-9 ]+ )?PRIVATE KEY-----|gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,}')


def check_name(name):
    if DENIED.search(name):
        raise RuntimeError('Credential material filename detected')


def check_content(stream):
    tail = b''
    while chunk := stream.read(1024*1024):
        if SECRET.search(tail+chunk):
            raise RuntimeError('Credential material detected')
        tail = chunk[-512:]


def scan(path, root):
    if path.is_symlink() or not path.is_file() or path.resolve() != path.absolute() or not path.is_relative_to(root):
        raise RuntimeError('Unexpected upload file type or location')
    check_name(path.relative_to(root).as_posix())
    if path.name.endswith('.tar.gz'):
        with tarfile.open(path,'r:gz') as archive:
            for item in archive:
                check_name(item.name)
                if item.isfile():
                    with archive.extractfile(item) as stream:
                        check_content(stream)
    elif path.suffix=='.zip':
        with zipfile.ZipFile(path) as archive:
            for item in archive.infolist():
                check_name(item.filename)
                if not item.is_dir():
                    with archive.open(item) as stream:
                        check_content(stream)
    else:
        with path.open('rb') as stream:
            check_content(stream)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group()
    source.add_argument('--base', help='Scan tracked files changed since this full revision')
    source.add_argument('--tracked', action='store_true', help='Scan the complete public checkout')
    args = parser.parse_args()
    if args.base or args.tracked:
        root = Path.cwd().resolve()
        if args.tracked:
            entries = subprocess.check_output(['git', 'ls-files', '--stage', '-z']).split(b'\0')
            names = [entry.split(b'\t', 1)[1] for entry in entries
                     if entry and not entry.startswith(b'160000 ')]
        else:
            from policy import revision
            names = subprocess.check_output(['git', 'diff', '--name-only', '--diff-filter=ACMRT',
                                             '-z', revision(args.base), 'HEAD', '--']).split(b'\0')
        paths = [root / os.fsdecode(name) for name in names if name]
    else:
        root = Path(os.environ['RUNNER_TEMP']).resolve()
        paths = [Path(name) for pattern in os.environ['SWARA_UPLOAD_PATHS'].splitlines()
                 if pattern.strip() for name in glob.glob(pattern.strip())]
    for path in paths:
        scan(path, root)
    print(f'Credential scan passed for {len(paths)} paths')


if __name__ == '__main__':
    main()
