# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Validate report inputs and compare coverage against an official line inventory."""

import argparse
import json
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor
from urllib.parse import urlencode
from urllib.request import urlopen
from collections import Counter
from pathlib import Path, PurePosixPath
from xml.etree import ElementTree
from zipfile import ZipFile

from common import JUCE_SHA

PROJECT = 'montronedsp_SWARAXT'
REQUIRED_PYTHON = ('scripts/ci/desktop.py', 'scripts/ci/validate-compile-commands.py',
                   'scripts/verify-qualification.py', 'Tools/generate_shruthi_factory_presets.py')
COVERAGE_KEYS = ('lines', 'covered_lines', 'conditions', 'covered_conditions')


def canonical_oid(value):
    if not isinstance(value, str) or not re.fullmatch(r'[0-9a-f]{40}', value):
        raise ValueError('Expected a canonical full SHA-1 object ID')
    return value


def checkout_identity(root):
    return subprocess.check_output(
        ['git', '--no-replace-objects', 'rev-parse', 'HEAD', 'HEAD:Source', 'HEAD^{tree}'],
        cwd=root, text=True).splitlines()


def submodule_status(root):
    return subprocess.check_output(
        ['git', 'submodule', 'status', '--recursive', '--'], cwd=root, text=True).splitlines()


def require_commits(root, revisions):
    revisions = [canonical_oid(revision) for revision in revisions]
    output = subprocess.check_output(
        ['git', '--no-replace-objects', 'cat-file', '--batch-check=%(objectname) %(objecttype)'],
        cwd=root, text=True, input=''.join(f'{revision}\n' for revision in revisions))
    if output.splitlines() != [f'{revision} commit' for revision in revisions]:
        raise ValueError('Coverage revision does not identify a local Git commit')


def changed_files(root, before, after):
    require_commits(root, (before, after))
    # diff-tree reads the comparison commit followed by its synthetic parent.
    output = subprocess.check_output(
        ['git', '--no-pager', '--no-replace-objects', 'diff-tree', '--stdin', '--no-commit-id',
         '--no-ext-diff', '--no-textconv', '--name-only', '-r', '-M', '-z'],
        cwd=root, input=f'{after} {before}\n'.encode('ascii'))
    return set(output[:-1].decode('utf-8').split('\0')) if output else set()


def file_at_revision(root, revision, path):
    request = f'{canonical_oid(revision)}^{{commit}}:{tracked_path(path)}\n'.encode('utf-8')
    output = subprocess.check_output(
        ['git', '--no-replace-objects', 'cat-file', '--batch=%(objecttype) %(objectsize)'],
        cwd=root, input=request)
    header, _, content = output.partition(b'\n')
    blob = re.fullmatch(rb'blob ([0-9]+)', header)
    if not blob or not content.endswith(b'\n') or len(content) != int(blob[1]) + 1:
        raise ValueError(f'Expected a Git blob at {path}')
    return content[:-1].decode('utf-8')


def counter(value):
    if not value.isdecimal():
        raise ValueError(f'Invalid nonnegative coverage counter: {value!r}')
    return int(value)


def normalized(path):
    if not isinstance(path, str) or re.search(r'[:\\\x00-\x1f\x7f\ud800-\udfff]', path):
        raise ValueError(f'Noncanonical coverage path: {path!r}')
    parsed = PurePosixPath(path)
    if parsed.is_absolute() or '..' in parsed.parts or str(parsed) != path:
        raise ValueError(f'Noncanonical coverage path: {path}')
    return parsed


def tracked_path(path):
    parsed = normalized(path)
    if not parsed.parts or path.startswith('-'):
        raise ValueError(f'Expected a repository-relative file path: {path!r}')
    return path


def file_rows(root, path, files, entries):
    path = str(normalized(path))
    target = root / path
    if path in files or not target.is_file() or target.resolve() != target:
        raise ValueError(f'Duplicate, missing or redirected coverage path: {path}')
    length = len(target.read_bytes().splitlines())
    rows = {}
    for line, hit, branches, covered in entries:
        if line in rows or not 1 <= line <= length or not 0 <= covered <= branches:
            raise ValueError(f'Invalid coverage row: {path}:{line}')
        rows[line] = (hit, branches, covered)
    files[path] = rows


def native_rows(entry):
    for line in entry.findall('lineToCover'):
        if line.get('covered') not in ('true', 'false'):
            raise ValueError('Invalid Generic Coverage boolean')
        yield (counter(line.attrib['lineNumber']), line.get('covered') == 'true',
               counter(line.get('branchesToCover', '0')), counter(line.get('coveredBranches', '0')))


def python_rows(entry):
    for line in entry.findall('lines/line'):
        condition = line.get('condition-coverage')
        hit = counter(line.attrib['hits']) > 0
        coverage = re.fullmatch(r'\d+% \((\d+)/(\d+)\)', condition) if condition is not None else None
        if (line.get('branch') == 'true') != bool(coverage) or (condition and coverage is None):
            raise ValueError(f'Invalid Cobertura condition coverage: {condition}')
        covered, branches = map(int, coverage.groups()) if coverage else (0, 0)
        yield counter(line.attrib['number']), hit, branches, covered


def load_reports(root, read):
    root = root.resolve()
    files = {}
    native = ElementTree.fromstring(read('coverage.xml'))
    python = ElementTree.fromstring(read('python-coverage.xml'))
    if native.tag != 'coverage' or native.get('version') != '1' or python.tag != 'coverage':
        raise ValueError('Unrecognized coverage report format')
    for entry in native.findall('file'):
        path = entry.attrib['path']
        if not path.startswith('Source/'):
            raise ValueError(f'Unexpected native report path: {path}')
        file_rows(root, path, files, native_rows(entry))
    sources = [normalized(s.text) for s in python.findall('sources/source')]
    for entry in python.findall('.//class'):
        path = normalized(entry.attrib['filename'])
        matches = {str(base / path) for base in sources if (root / base / path).is_file()}
        if len(matches) != 1 or path.suffix != '.py' or path.name.startswith('test_'):
            raise ValueError(f'Unrecognized Python coverage path: {path}')
        found = matches.pop()
        if not found.startswith(('Tools/', 'scripts/')):
            raise ValueError(f'Unexpected Python report path: {found}')
        file_rows(root, found, files, python_rows(entry))
    return files


def covered_witness(root, reports, path, fragment, branches):
    lines = (root / path).read_text().splitlines()
    line, = (i for i, text in enumerate(lines, 1) if fragment in text)
    hit, _, covered = reports.get(path, {}).get(line, (False, 0, 0))
    if not hit or covered < branches:
        raise ValueError(f'Missing expected execution: {path}:{line}')
    return {'path': path, 'line': line, 'covered_branches': covered}


def validate_ctests(directory):
    selected = json.loads((directory / 'coverage-selection.json').read_bytes())
    registered = {test['name'] for test in json.loads((directory / 'registered-ctests.json').read_bytes())['tests']}
    if not selected or len(set(selected)) != len(selected) or set(selected) - registered:
        raise ValueError('Missing or duplicate CTest registration')
    for name in selected:
        if not re.fullmatch(r'[A-Za-z0-9_-]+', name):
            raise ValueError(f'Invalid CTest name: {name}')
        root = ElementTree.parse(directory / (name + '.xml')).getroot()
        cases = list(root.iter('testcase'))
        if (len(cases) != 1 or cases[0].get('name') != name or cases[0].get('status') != 'run'
                or any(cases[0].find(tag) is not None for tag in ('failure', 'error', 'skipped'))):
            raise ValueError(f'CTest execution not verified: {name}')
    return len(selected)


def attest(root, directory, revision, source_tree):
    canonical_oid(revision)
    canonical_oid(source_tree)
    head, source, tree = checkout_identity(root)
    if head != revision or source != source_tree:
        raise ValueError('Coverage checkout identity mismatch')
    read = lambda name: (directory / name).read_bytes()
    toolchain = read('toolchain.txt').decode().splitlines()
    if not toolchain or toolchain[0].split() != [revision, tree]:
        raise ValueError('Coverage toolchain revision or tree mismatch')
    if JUCE_SHA not in toolchain or not any(line.startswith('g++ ') for line in toolchain):
        raise ValueError('Missing JUCE or GCC toolchain provenance')
    dependencies = submodule_status(root)
    recorded = [line.split()[:2] for line in toolchain[1:] if line.startswith(' ')]
    live = [line.split()[:2] for line in dependencies]
    if live != recorded or not live or any(not re.fullmatch('[0-9a-f]{40}', sha) for sha, _ in live):
        raise ValueError('Coverage dependency checkout differs from the recorded submodules')
    counts = read('gcc-coverage-instrumentation.txt').decode().strip()
    if not re.fullmatch(r'Verified --coverage -fprofile-update=atomic in [1-9]\d* C and [1-9]\d* C\+\+ object commands', counts):
        raise ValueError('Missing atomic GCC coverage instrumentation evidence')
    reports = load_reports(root, read)
    for path in REQUIRED_PYTHON:
        if not any(hit for hit, _, _ in reports.get(path, {}).values()):
            raise ValueError(f'Missing executed Python coverage: {path}')
    specs = [
        ('Source/Engine/Filter/FilterRateConverter.h', 'result = factor_ == 2 ? decimateFinite<2>', 2),
        ('Source/Engine/Filter/FilterRateConverter.h', 'std::fegetround() != FE_DOWNWARD', 2),
        ('Source/Engine/SwaraXtEngine.cpp', 'if (copyTuning && stableTuning_', 2),
        ('Source/Engine/SwaraXtEngine.cpp', '*stableTuning_ = *tuningSlots_[static_cast<size_t>(slot)];', 0),
    ]
    witnesses = [covered_witness(root, reports, *spec) for spec in specs]
    return {'revision': revision, 'source_tree': source_tree, 'coverage_paths': len(reports),
             'toolchain': toolchain[1:], 'witnesses': witnesses,
            'tests': validate_ctests(directory) if (directory / 'coverage-selection.json').exists() else None,
            'report_bytes': {name: (directory / name).stat().st_size
                             for name in ('coverage.xml', 'python-coverage.xml')}}


def coverage_counts():
    return Counter(dict.fromkeys(COVERAGE_KEYS, 0))


def totals(path_rows):
    counts = coverage_counts()
    for is_new, hits, total_branches, covered_branches in path_rows.values():
        if is_new:
            counts.update(lines=int(hits is not None), covered_lines=int(bool(hits)),
                          conditions=total_branches, covered_conditions=covered_branches)
    return counts


def denominator(counts):
    return counts['lines'] + counts['conditions']


def sum_covered(counts):
    return counts['covered_lines'] + counts['covered_conditions']


def metrics(counts):
    total, covered = denominator(counts), sum_covered(counts)
    return {**counts, 'total': total, 'covered': covered, 'percent': 100 * covered / total if total else None,
            'deficit80': max(0, (80 * total + 99) // 100 - covered),
            'deficit85': max(0, (85 * total + 99) // 100 - covered)}


def validate_inventory(inventory):
    if (not isinstance(inventory, dict) or not isinstance(inventory.get('analysis'), str)
            or not inventory['analysis'] or not isinstance(inventory.get('files'), list)):
        raise ValueError('Invalid coverage inventory')
    canonical_oid(inventory.get('revision'))
    paths = set()
    for item in inventory['files']:
        if not isinstance(item, dict) or not isinstance(item.get('lines'), dict):
            raise ValueError('Invalid coverage file inventory')
        path = tracked_path(item.get('path'))
        if path in paths:
            raise ValueError(f'Duplicate inventory path: {path}')
        paths.add(path)
        for line, row in item['lines'].items():
            if (type(line) not in (int, str) or not re.fullmatch(r'[1-9][0-9]*', str(line))
                    or not isinstance(row, list) or len(row) != 4):
                raise ValueError(f'Invalid inventory row: {path}:{line}')
            is_new, hits, branches, covered = row
            if (type(is_new) is not bool or (hits is not None and (type(hits) is not int or hits < 0))
                    or type(branches) is not int or type(covered) is not int or not 0 <= covered <= branches
                    or (hits is None and branches)):
                raise ValueError(f'Invalid inventory counters: {path}:{line}')


def budget(inventory, baseline, candidate, changed, *, partial=False):
    """Compare combined campaigns from equivalent compiler and coverage configurations.

    For matched outcome counts, compare the two complete aggregates. Preserve
    uncredited hits when the scanner did not expose a stable outcome mapping.
    """
    validate_inventory(inventory)
    official, projected = coverage_counts(), coverage_counts()
    unmatched = Counter()
    differences = []
    for item in inventory['files']:
        path = item['path']
        rows = item['lines']
        count = totals(rows)
        official.update(count)
        updated = count.copy()
        old, new = baseline.get(path, {}), candidate.get(path, {})
        if path in changed and denominator(count):
            unmatched['changed_existing_items'] += denominator(count)
            updated['covered_lines'] = updated['covered_conditions'] = 0
        else:
            for line, (is_new, hits, branches, covered) in rows.items():
                if not is_new or hits is None:
                    continue
                previous = old.get(int(line), (False, 0, 0))
                now = new.get(int(line))
                if partial and now is None:
                    continue
                now = now or (False, 0, 0)
                if bool(hits) == previous[0]:
                    delta = int(now[0]) - int(previous[0])
                    updated['covered_lines'] += max(0, delta) if partial else delta
                elif not now[0] and not partial:
                    updated['covered_lines'] -= bool(hits)
                    unmatched['line_mapping'] += 1
                if not branches:
                    if now[1] and not previous[1] and not partial:
                        updated['conditions'] += now[1]
                        unmatched['new_condition_outcomes'] += now[1]
                    continue
                if previous[1:] == (branches, covered) and now[1] == branches:
                    # Never sum outcomes across independently aggregated partial reports.
                    delta = now[2] - covered
                    if not partial or now[2] == branches:
                        updated['covered_conditions'] += delta
                elif not now[0] and not partial:
                    updated['covered_conditions'] -= covered
                    unmatched['condition_mapping'] += branches
                elif previous[1:] != now[1:]:
                    unmatched['condition_mapping'] += branches
        projected.update(updated)
        differences.append({'path': path, 'official': dict(count), 'projected': dict(updated),
                            'delta_lines': updated['covered_lines'] - count['covered_lines'],
                            'delta_conditions': updated['covered_conditions'] - count['covered_conditions'],
                            'missing_from_candidate': path not in candidate and path in baseline and not partial})
    known = {item['path'] for item in inventory['files']}
    extra = set(candidate) - known
    # Reserve reported executable items from new or changed paths. Sonar can
    # introduce additional outcomes, so the PR must record scope uncertainty.
    for path in extra | (changed & set(candidate)):
        rows = candidate[path]
        projected.update(lines=len(rows), conditions=sum(row[1] for row in rows.values()))
        unmatched['new_or_changed_report_rows'] += len(rows)
    return {'analysis': inventory['analysis'], 'baseline_revision': inventory['revision'],
            'official': metrics(official), 'projected': metrics(projected),
            'unresolved': dict(unmatched), 'new_report_paths': sorted(extra),
            'lost_coverage': [r for r in differences if min(r['delta_lines'], r['delta_conditions']) < 0],
            'files': sorted(differences, key=lambda r: denominator(r['official']) - sum_covered(r['official']),
                            reverse=True)}


def sonar(endpoint, **parameters):
    with urlopen('https://sonarcloud.io/api/' + endpoint + '?' + urlencode(parameters), timeout=30) as response:
        return json.load(response)


def capture_inventory(root):
    """Fetch one consistent main snapshot through the public read-only API."""
    def latest():
        row = sonar('project_analyses/search', project=PROJECT, ps=1)['analyses'][0]
        return row['key'], canonical_oid(row['revision'])

    analysis, revision = latest()
    paths = []
    while True:
        page = sonar('measures/component_tree', component=PROJECT, strategy='leaves', qualifiers='FIL',
                     ps=100, p=len(paths) // 100 + 1, metricKeys='new_lines_to_cover,new_conditions_to_cover')
        paths.extend(page['components'])
        if len(paths) >= page['paging']['total']:
            break
    for item in paths:
        tracked_path(item['path'])
    require_commits(root, (revision,))

    def read(item):
        name = item['path']
        lines = {}
        if item['measures']:
            old_source = file_at_revision(root, revision, name)
            for start in range(1, len(old_source.splitlines()) + 1, 400):
                page = sonar('sources/lines', key=item['key'], **{'from': start, 'to': start + 399})
                for row in page['sources']:
                    if row.get('isNew') and 'lineHits' in row:
                        lines[row['line']] = [True, row['lineHits'], row.get('conditions', 0),
                                              row.get('coveredConditions', 0)]
        expected = {m['metric']: int(m['periods'][0]['value'])
                    for m in item['measures'] if m.get('periods')}
        counts = totals(lines)
        if (counts['lines'] != expected.get('new_lines_to_cover', 0)
                or counts['conditions'] != expected.get('new_conditions_to_cover', 0)):
            raise ValueError(f'Incomplete official new-code line inventory: {name}')
        return {'path': name, 'lines': lines}

    with ThreadPoolExecutor(max_workers=6) as workers:
        files = list(workers.map(read, paths))
    if latest() != (analysis, revision):
        raise ValueError('Sonar main changed while collecting the coverage inventory')
    inventory = {'analysis': analysis, 'revision': revision, 'files': files}
    validate_inventory(inventory)
    return inventory


def official_reports(inventory):
    return {f['path']: {int(n): (bool(hit), branches, covered)
                       for n, (new, hit, branches, covered) in f['lines'].items() if new and hit is not None}
            for f in inventory['files']}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_subparsers(dest='command', required=True)
    integrity = modes.add_parser('validate')
    compare = modes.add_parser('compare')
    for mode in (integrity, compare):
        mode.add_argument('--root', type=Path, default=Path.cwd())
        mode.add_argument('--evidence', type=Path, required=True)
        mode.add_argument('--revision', required=True)
        mode.add_argument('--source-tree', required=True)
    compare.add_argument('--inventory', type=Path)
    compare.add_argument('--baseline', type=Path)
    args = parser.parse_args()
    inventory = None
    if args.command == 'compare' and args.inventory:
        inventory = json.loads(args.inventory.read_text())
        validate_inventory(inventory)
    result = attest(args.root, args.evidence, args.revision, args.source_tree)
    if args.command == 'compare':
        if inventory is None:
            inventory = capture_inventory(args.root)
        old_rev = inventory['revision']
        before = official_reports(inventory)
        if args.baseline:
            with ZipFile(args.baseline) as original:
                if original.read('toolchain.txt').decode().split()[0] != old_rev:
                    raise ValueError('Baseline reports differ from the official inventory revision')
                before = load_reports(args.root, original.read)
        after = load_reports(args.root, lambda name: (args.evidence / name).read_bytes())
        changed = changed_files(args.root, old_rev, args.revision)
        result['budget'] = budget(inventory, before, after, changed)
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
