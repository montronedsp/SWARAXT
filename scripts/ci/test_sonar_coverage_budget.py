# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
import json
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from sonar_coverage_budget import (JUCE_SHA, REQUIRED_PYTHON, attest, budget, capture_inventory,
                                   changed_files, covered_witness, file_at_revision, load_reports,
                                   main, validate_ctests, validate_inventory)


REVISION = 'a' * 40


class CoverageReportTests(unittest.TestCase):
    def setUp(self):
        self.root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        for name in ('Source/engine.cc', 'scripts/tool.py', 'Tools/tool.py'):
            path = self.root / name
            path.parent.mkdir(exist_ok=True)
            path.write_text('control\nresult\n')

    def reports(self, native=None, python=None):
        cpp = '<lineToCover lineNumber="1" covered="true" branchesToCover="2" coveredBranches="1"/>'
        xml = '<coverage version="1"><file path="Source/engine.cc">' + cpp + '</file></coverage>'
        py = ('<coverage><sources><source>scripts</source></sources>'
              '<packages><package><classes><class filename="tool.py"><lines>'
              '<line number="2" hits="1" branch="true" condition-coverage="50% (1/2)"/>'
              '</lines></class></classes></package></packages></coverage>')
        return load_reports(self.root, {'coverage.xml': native or xml,
                                       'python-coverage.xml': python or py}.__getitem__)

    def test_reports_use_the_same_line_and_condition_representation(self):
        actual = self.reports()
        self.assertEqual(actual, {'Source/engine.cc': {1: (True, 2, 1)},
                                  'scripts/tool.py': {2: (True, 2, 1)}})
        self.assertEqual(covered_witness(self.root, actual, 'Source/engine.cc', 'control', 1),
                         {'path': 'Source/engine.cc', 'line': 1, 'covered_branches': 1})
        with self.assertRaisesRegex(ValueError, 'Missing expected execution'):
            covered_witness(self.root, actual, 'Source/engine.cc', 'control', 2)

    def test_rejects_path_escape_alias_and_duplicate_line(self):
        for path in ('Source/../scripts/tool.py', 'Source//engine.cc', '/Source/engine.cc'):
            with self.subTest(path=path), self.assertRaises(ValueError):
                self.reports(native=f'<coverage version="1"><file path="{path}"/></coverage>')
        for row in ('<lineToCover lineNumber="3" covered="true"/>',
                    '<lineToCover lineNumber="1" covered="false" branchesToCover="1" coveredBranches="2"/>',
                    '<lineToCover lineNumber="1" covered="true" coveredBranches="-1"/>',
                    '<lineToCover lineNumber="1" covered="true"/>' * 2):
            with self.subTest(row=row), self.assertRaises(ValueError):
                self.reports(native=f'<coverage version="1"><file path="Source/engine.cc">{row}</file></coverage>')

    def test_rejects_ambiguous_python_paths_and_invalid_conditions(self):
        with self.assertRaisesRegex(ValueError, 'Unrecognized Python coverage path'):
            self.reports(python='<coverage><sources><source>scripts</source><source>Tools</source>'
                         '</sources><class filename="tool.py"/></coverage>')
        for xml in ('<line number="1" hits="-1"/>',
                    '<line number="1" hits="1" branch="true" condition-coverage="broken"/>'):
            with self.subTest(xml=xml), self.assertRaises(ValueError):
                self.reports(python='<coverage><sources><source>scripts</source></sources>'
                             '<class filename="tool.py"><lines>' + xml + '</lines></class></coverage>')


class CoverageProjectionTests(unittest.TestCase):
    def setUp(self):
        self.inventory = {'analysis': 'analysis-id', 'revision': REVISION, 'files': [
            {'path': 'Source/engine.cc', 'lines': {
                '1': [True, 1, 2, 1], '2': [True, 0, 0, 0],
                '3': [False, 0, 0, 0], '4': [True, None, 0, 0]}},
            {'path': 'Tools/tool.py', 'lines': {'2': [True, 0, 0, 0]}},
        ]}
        self.start = {'Source/engine.cc': {1: (True, 2, 1), 2: (False, 0, 0)}}

    def test_exact_replay_and_combined_campaign(self):
        replay = budget(self.inventory, self.start, self.start, set())
        self.assertEqual(replay['official'], replay['projected'])
        self.assertEqual(replay['official']['deficit80'], 2)
        next_ = {'Source/engine.cc': {1: (True, 2, 2), 2: (True, 0, 0), 3: (True, 0, 0)},
                 'Tools/tool.py': {2: (True, 0, 0)}}
        result = budget(self.inventory, self.start, next_, set())
        self.assertEqual(result['projected']['covered'], 5)
        self.assertEqual(result['projected']['total'], 5)

    def test_does_not_union_unknown_partial_outcomes(self):
        result = budget(self.inventory, self.start, {'Source/engine.cc': {1: (True, 4, 4)}}, set(), partial=True)
        self.assertEqual(result['projected'], result['official'])
        self.assertEqual(result['unresolved']['condition_mapping'], 2)

    def test_lost_coverage_and_changed_file_are_flagged(self):
        result = budget(self.inventory, self.start, {}, set())
        self.assertEqual(result['projected']['covered'], 0)
        self.assertTrue(result['lost_coverage'][0]['missing_from_candidate'])
        result = budget(self.inventory, self.start, self.start, {'Source/engine.cc'})
        self.assertIn('changed_existing_items', result['unresolved'])
        self.assertGreater(result['projected']['total'], result['official']['total'])

    def test_zero_denominator_and_empty_per_file_counters(self):
        inventory = {**self.inventory, 'files': []}
        result = budget(inventory, {}, {}, set())
        self.assertEqual(result['files'], [])
        self.assertEqual(result['official'], {'lines': 0, 'covered_lines': 0, 'conditions': 0,
                         'covered_conditions': 0, 'total': 0, 'covered': 0, 'percent': None,
                         'deficit80': 0, 'deficit85': 0})
        self.assertEqual(result['projected'], result['official'])
        empty = {'path': 'Source/empty.cc', 'lines': {}}
        historical = {'path': 'Source/old.cc', 'lines': {1: [False, 1, 2, 1]}}
        inventory['files'] = [empty, historical, *self.inventory['files']]
        result = budget(inventory, self.start, self.start, {empty['path']})
        self.assertEqual(result['official'], result['projected'])
        self.assertEqual([item['path'] for item in result['files']],
                         ['Source/engine.cc', 'Tools/tool.py', empty['path'], historical['path']])
        empty_counts = result['files'][-2]['official']
        self.assertEqual(result['files'][-1]['official'], empty_counts)
        self.assertEqual(set(empty_counts.values()), {0})

    def test_rejects_malformed_inventory(self):
        for inventory in (None, [], {'analysis': '', 'revision': REVISION, 'files': []},
                          {**self.inventory, 'files': {}}, {**self.inventory, 'files': [None]},
                          {**self.inventory, 'files': self.inventory['files'] * 2}):
            with self.subTest(inventory=inventory), self.assertRaises(ValueError):
                validate_inventory(inventory)
        for line, row in [('01', [True, 1, 0, 0]), (True, [True, 1, 0, 0]),
                          ('1', [1, 1, 0, 0]), ('1', [True, True, 0, 0]),
                          ('1', [True, -1, 0, 0]), ('1', [True, None, 1, 0]),
                          ('1', [True, 1, '0', 0]), ('1', [True, 1, 0, -1]),
                          ('1', [True, 1, 0, 1]), ('1', [True, 1, 0]), ('1', None)]:
            with self.subTest(line=line, row=row), self.assertRaises(ValueError):
                budget({**self.inventory, 'files': [{'path': 'Source/engine.cc', 'lines': {line: row}}]},
                       {}, {}, set())


class CoverageGitTests(unittest.TestCase):
    def test_rejects_invalid_revision_and_path_before_git(self):
        root = Path.cwd()
        with patch('sonar_coverage_budget.subprocess.check_output') as run:
            for value in ('--output=/tmp/bad', 'HEAD', REVISION[:-1], REVISION.upper(),
                          REVISION + '^', REVISION + '\n', None, 7, [REVISION]):
                with self.subTest(revision=value):
                    with self.assertRaisesRegex(ValueError, 'canonical full SHA-1'):
                        changed_files(root, REVISION, value)
                    with self.assertRaisesRegex(ValueError, 'canonical full SHA-1'):
                        file_at_revision(root, value, 'Source/engine.cc')
                    with self.assertRaisesRegex(ValueError, 'canonical full SHA-1'):
                        attest(root, root, REVISION, value)
            for value in ('', '.', 'a//b', '../a', '/a', 'a/./b', 'a/../b', '-a', 'a:',
                          'a\\b', 'a\n' + REVISION, 'a\x00b', 'a\ud800b', Path('a'), None,
                          {'path': 'a'}):
                with self.subTest(path=value), self.assertRaises(ValueError):
                    file_at_revision(root, REVISION, value)
            run.assert_not_called()

    def test_rejects_bad_api_and_saved_json_inputs_before_git(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        arguments = ['budget', 'compare', '--root', str(root), '--revision', REVISION,
                     '--source-tree', REVISION, '--evidence', str(root)]
        with patch('sonar_coverage_budget.subprocess.check_output') as run:
            for revision, path in (('--help', 'Source/engine.cc'), (REVISION, 'Source/../tool.py'),
                                   (REVISION, []), (REVISION, 'Source/engine.cc\n--help')):
                with self.subTest(revision=revision, path=path):
                    snapshot = {'analyses': [{'key': 'id', 'revision': revision}]}
                    page = {'paging': {'total': 1}, 'components': [{'path': path, 'measures': []}]}
                    with patch('sonar_coverage_budget.sonar', side_effect=[snapshot, page]):
                        with self.assertRaises(ValueError):
                            capture_inventory(root)
                    saved = root / 'inventory.json'
                    saved.write_text(json.dumps({'analysis': 'id', 'revision': revision,
                                                  'files': [{'path': path, 'lines': {}}]}))
                    with patch('sys.argv', [*arguments, '--inventory', str(saved)]):
                        with self.assertRaises(ValueError):
                            main()
            with patch('sys.argv', [*arguments, '--revision=--help']), self.assertRaises(ValueError):
                main()
            run.assert_not_called()

    def test_git_plumbing_reads_only_the_requested_commit_and_tree_difference(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory(prefix='--coverage-git-')))

        def execute(*args):
            return subprocess.check_output(['git', *args], cwd=root, text=True).strip()

        def commit():
            execute('add', '--all')
            execute('-c', 'user.name=Coverage Test', '-c', 'user.email=coverage@example.invalid',
                    '-c', 'commit.gpgsign=false', 'commit', '-qm', 'Coverage fixture')
            return execute('rev-parse', 'HEAD')

        execute('init', '-q', '--object-format=sha1')
        source = root / 'Source'
        source.mkdir()
        original = source / 'before.txt'
        renamed = source / 'renamed ü.txt'
        original.write_bytes(b'First\r\nSecond\n')
        removed = source / 'removed.txt'
        removed.write_bytes(b'Delete me\n')
        before = commit()
        original.rename(renamed)
        removed.unlink()
        (source / 'added.txt').write_bytes(b'Added\n')
        after = commit()
        self.assertEqual(file_at_revision(root, before, 'Source/before.txt').splitlines(), ['First', 'Second'])
        self.assertEqual(file_at_revision(root, after, 'Source/renamed ü.txt'), 'First\r\nSecond\n')
        for path in ('Source', 'Source/before.txt'):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, 'Expected a Git blob'):
                file_at_revision(root, after, path)
        for first, last in ((before, after), (after, before), (after, after)):
            expected = set(filter(None, execute('-c', 'diff.renames=true', 'diff',
                                                '--name-only', '-z', first, last, '--').split('\0')))
            self.assertEqual(changed_files(root, first, last), expected)
        for invalid in ('0' * 40, execute('rev-parse', 'HEAD^{tree}')):
            with self.assertRaisesRegex(ValueError, 'does not identify a local Git commit'):
                changed_files(root, before, invalid)


class CoverageEvidenceTests(unittest.TestCase):
    def test_executed_junit_must_match_the_registered_selection(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        selection = root / 'coverage-selection.json'
        selection.write_text(json.dumps(['FuzzSmoke']))
        (root / 'registered-ctests.json').write_text(json.dumps({'tests': [{'name': 'FuzzSmoke'}]}))
        junit = root / 'FuzzSmoke.xml'
        junit.write_text('<testsuite><testcase name="FuzzSmoke" status="run"/></testsuite>')
        self.assertEqual(validate_ctests(root), 1)
        junit.write_text('<testsuite><testcase name="FuzzSmoke" status="run"><failure/></testcase></testsuite>')
        with self.assertRaisesRegex(ValueError, 'execution not verified'):
            validate_ctests(root)
        selection.write_text(json.dumps(['Unknown']))
        with self.assertRaisesRegex(ValueError, 'CTest registration'):
            validate_ctests(root)

    def test_inventory_rejects_analysis_drift_and_maps_only_executable_new_lines(self):
        latest = iter([{'key': key, 'revision': REVISION} for key in ('id', 'id', 'id', 'new-id')])

        def sonar(endpoint, **parameters):
            if endpoint == 'project_analyses/search':
                return {'analyses': [next(latest)]}
            if endpoint == 'measures/component_tree':
                self.assertEqual(parameters['p'], 1)
                return {'paging': {'total': 1}, 'components': [{'path': 'Source/engine.cc',
                         'key': 'key', 'measures': [
                             {'metric': 'new_lines_to_cover', 'periods': [{'value': '1'}]},
                             {'metric': 'new_conditions_to_cover', 'periods': [{'value': '2'}]}]}]}
            self.assertEqual(endpoint, 'sources/lines')
            self.assertEqual(parameters['key'], 'key')
            return {'sources': [{'line': 1, 'isNew': True, 'lineHits': 0, 'conditions': 2, 'coveredConditions': 0},
                                {'line': 2, 'isNew': True},
                                {'line': 3, 'lineHits': 1}]}

        with patch('sonar_coverage_budget.file_at_revision', return_value='first\ncomment\nthird'), \
                patch('sonar_coverage_budget.require_commits'), \
                patch('sonar_coverage_budget.sonar', side_effect=sonar):
            data = capture_inventory(Path.cwd())
            self.assertEqual(data['files'], [{'path': 'Source/engine.cc', 'lines': {1: [True, 0, 2, 0]}}])
            with self.assertRaisesRegex(ValueError, 'changed while collecting'):
                capture_inventory(Path.cwd())

    def test_integrity_binds_report_witnesses_and_toolchain_to_checkout(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        evidence = root / 'report'
        evidence.mkdir()
        revision, tree, source_tree = 'a' * 40, 'b' * 40, 'c' * 40
        dep = 'd' * 40
        (evidence / 'toolchain.txt').write_text(
            f'{revision} {tree}\n {dep} third_party/shruthi-1\n{JUCE_SHA}\ng++ (fixture)\n')
        flags = evidence / 'gcc-coverage-instrumentation.txt'
        flags.write_text('Verified --coverage -fprofile-update=atomic in 1 C and 5 C++ object commands\n')
        pairs = {
            'Source/Engine/Filter/FilterRateConverter.h': [
                'result = factor_ == 2 ? decimateFinite<2>', 'std::fegetround() != FE_DOWNWARD'],
            'Source/Engine/SwaraXtEngine.cpp': [
                'if (copyTuning && stableTuning_', '*stableTuning_ = *tuningSlots_[static_cast<size_t>(slot)];'],
        }
        native = '<coverage version="1">'
        for path, fragments in pairs.items():
            target = root / path
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text('\n'.join(fragments))
            native += f'<file path="{path}">'
            for number in (1, 2):
                native += (f'<lineToCover lineNumber="{number}" covered="true" '
                           'branchesToCover="2" coveredBranches="2"/>')
            native += '</file>'
        (evidence / 'coverage.xml').write_text(native + '</coverage>')
        python = '<coverage><sources><source>.</source></sources>'
        for name in REQUIRED_PYTHON:
            target = root / name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text('value = 1\n')
            python += f'<class filename="{name}"><lines><line number="1" hits="1"/></lines></class>'
        (evidence / 'python-coverage.xml').write_text(python + '</coverage>')

        with patch('sonar_coverage_budget.checkout_identity', return_value=[revision, source_tree, tree]), \
                patch('sonar_coverage_budget.submodule_status', return_value=[f'{dep} third_party/shruthi-1']):
            result = attest(root, evidence, revision, source_tree)
            self.assertEqual(result['source_tree'], source_tree)
            self.assertEqual(len(result['witnesses']), 4)
            with self.assertRaisesRegex(ValueError, 'checkout identity mismatch'):
                attest(root, evidence, '0' * 40, source_tree)
            flags.write_text('Verified --coverage -fprofile-update=single in 1 C and 5 C++ object commands\n')
            with self.assertRaisesRegex(ValueError, 'Missing atomic GCC'):
                attest(root, evidence, revision, source_tree)
