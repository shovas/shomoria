#!/usr/bin/env python3
"""Tests for generation, valid shrinking, execution, and replay diagnostics."""
import argparse
import copy
import json
from pathlib import Path
import shutil
import sys
import tempfile
import unittest
from generated_cases import FAMILIES, ROGUE, InvalidCandidate, action_groups, derive_properties, generate_case
from generate_scenarios import save_failure
from scenario_execution import RunResult, ScenarioExecutor, first_difference
from scenario_format import compile_scenario
from scenario_minimizer import Minimizer

parser = argparse.ArgumentParser()
parser.add_argument('--build-dir', type=Path, required=True)
args, remaining = parser.parse_known_args()
EXECUTOR = ScenarioExecutor(args.build_dir, timeout=2)

class GeneratorTests(unittest.TestCase):
    def test_generation_is_indexed_and_reproducible(self):
        for index in range(20):
            family, document = generate_case(42, index)
            self.assertEqual((family, document), generate_case(42, index))
            self.assertEqual(family, FAMILIES[index % len(FAMILIES)])
            self.assertNotEqual(document['seed'], generate_case(43, index)[1]['seed'])
            compile_scenario(document)
            self.assertTrue(document['check_replay'] and document['check_invariants'])
            self.assertFalse(document['options']['random_monsters'])

    def test_movement_and_pickup_agree_across_keymaps(self):
        keypad_to_rogue = {str(direction): key for key, direction in ROGUE.items()}
        for index in (0, 1, 5, 6, 10, 11):
            with self.subTest(seed=2026, index=index):
                family, original = generate_case(2026, index)
                translated = copy.deepcopy(original)
                rogue = original['options']['roguelike']
                translated['options']['roguelike'] = not rogue
                for action in translated['actions']:
                    if 'keys' in action:
                        key = action['keys']
                        action['keys'] = str(ROGUE[key]) if rogue else keypad_to_rogue[key]
                result = EXECUTOR.run_document(original)
                equivalent = EXECUTOR.run_document(derive_properties(translated, family))
                self.assertEqual(result.code, 0, result.records[-1:])
                self.assertEqual(equivalent.code, 0, equivalent.records[-1:])
                fields = ('turn', 'player', 'player_status', 'inventory', 'objects', 'monsters', 'rng_state')
                observed = {field: result.state[field] for field in fields}
                expected = {field: equivalent.state[field] for field in fields}
                self.assertIsNone(first_difference(expected, observed))

    def test_reductions_recompute_the_oracle(self):
        document = {'options': {'random_monsters': False}, 'actions': [{'keys': '6'}, {'step': True}, {'keys': '6'}, {'step': True}]}
        original = derive_properties(document, 'movement')
        self.assertEqual(original['expect']['position'], [8, 23])
        candidate = copy.deepcopy(original)
        candidate['actions'] = candidate['actions'][:2]
        normalized = derive_properties(candidate, 'movement')
        self.assertEqual(normalized['expect']['position'], [8, 22])
        self.assertEqual(EXECUTOR.run_document(normalized, persist_failure=False).code, 0)

    def test_invalid_candidate_cannot_reach_probe(self):
        _, document = generate_case(42, 2)
        document['player']['inventory'] = []
        calls = []
        minimizer = Minimizer(lambda value: calls.append(value) or True,
                              lambda value: derive_properties(value, 'consumables'), 5)
        self.assertIsNone(minimizer.accept(document))
        self.assertEqual(calls, [])
        with self.assertRaises(InvalidCandidate):
            action_groups([{'keys': '6'}])

    def test_minimizer_retains_complete_commands(self):
        document = {'actions': [{'keys': '8'}, {'step': True}, {'keys': '6'}, {'step': True}, {'keys': '4'}, {'step': True}],
                    'objects': [{'kind': 'ration', 'at': [8, 25]}]}
        normalized = derive_properties(document, 'movement')
        minimizer = Minimizer(lambda value: any(action == {'keys': '6'} for action in value['actions']),
                              lambda value: derive_properties(value, 'movement'), 60)
        result = minimizer.minimize(normalized)
        self.assertEqual(result['actions'], [{'keys': '6'}, {'step': True}])
        self.assertEqual(result['objects'], [])
        self.assertEqual(result['expect']['position'], [8, 22])
        self.assertLessEqual(minimizer.attempts, 60)

    def test_budget_bounds_candidate_work(self):
        _, document = generate_case(42, 0)
        minimizer = Minimizer(lambda value: False, lambda value: derive_properties(value, 'movement'), 3)
        self.assertEqual(minimizer.minimize(document), document)
        self.assertEqual(minimizer.attempts, 3)

    def test_real_failure_is_minimized_and_replayed(self):
        family, document = generate_case(42, 1)
        document['expect']['gold'] = 1  # Deliberate assertion fault; no engine mutation hook.
        original = EXECUTOR.run_document(document)
        self.assertEqual(original.signature, ('assertion', 'player.gold'))
        self.addCleanup(shutil.rmtree, original.artifacts)
        with tempfile.TemporaryDirectory() as directory:
            destination, report = save_failure(EXECUTOR, document, original, family, 42, 1, directory, 80)
            reduced = json.loads((destination / 'minimized.json').read_text())
            self.assertTrue(report['reduction_reproduced'])
            self.assertLess(len(reduced['actions']), len(document['actions']))
            self.assertEqual(reduced.get('objects'), [])
            self.assertEqual(reduced['player'].get('inventory'), [])
            self.assertEqual(EXECUTOR.run_document(reduced, persist_failure=False).signature, original.signature)
            self.assertTrue((destination / 'minimized-run/failure-state.json').exists())
            self.assertTrue((destination / 'original-run/scenario.json').exists())

    def test_failure_signatures_do_not_accept_invalid_fixtures(self):
        result = EXECUTOR.run_document({'objects': [{'kind': 'closed_door', 'at': [8, 21]}]}, persist_failure=False)
        self.assertEqual(result.signature[0], 'invalid_scenario')
        invariant = RunResult(1, b'{"error":"bad","invariant":"inventory_weight"}\n')
        self.assertEqual(invariant.signature, ('invariant', 'inventory_weight'))

    def test_replay_diff_reports_the_changed_field(self):
        difference = first_difference({'player': {'hp': 4}}, {'player': {'hp': 3}})
        self.assertEqual(difference, {'path': '$.player.hp', 'expected': 4, 'actual': 3})
        self.assertIsNone(first_difference({'value': [1, True]}, {'value': [1, True]}))

    def test_replay_failure_is_machine_readable(self):
        class DifferentReplay(ScenarioExecutor):
            def __init__(self):
                super().__init__(EXECUTOR.build)
                self.calls = 0
            def run_process(self, work):
                self.calls += 1
                return RunResult(0, (json.dumps({'state': {'player': {'hp': self.calls}}}) + '\n').encode())
        with tempfile.TemporaryDirectory() as directory:
            result = DifferentReplay().run_document({'check_replay': True}, artifact_dir=Path(directory) / 'failure')
            self.assertEqual(result.signature, ('determinism', '$.player.hp'))
            self.assertEqual(result.records[-1]['difference']['actual'], 2)
            self.assertEqual(json.loads((result.artifacts / 'failure-state.json').read_text())['player']['hp'], 1)
            self.assertEqual(json.loads((result.artifacts / 'replay-state.json').read_text())['player']['hp'], 2)

    def test_protocol_errors_are_not_fixture_errors(self):
        class BadProtocol(ScenarioExecutor):
            def run_process(self, work):
                return RunResult(0, b'not-json\n')
        result = BadProtocol(EXECUTOR.build).run_document({}, persist_failure=False)
        self.assertEqual(result.signature, ('protocol',))

    def test_missing_script_retains_machine_readable_diagnostics(self):
        result = EXECUTOR.run_script_file(EXECUTOR.build / 'missing-script-for-test.txt',
                                          Path(__file__).parent / 'fixtures/corridor.txt')
        self.addCleanup(shutil.rmtree, result.artifacts)
        self.assertEqual(result.signature[0], 'invalid_scenario')
        self.assertTrue((result.artifacts / 'stdout.jsonl').exists())

    def test_invalid_json_null_is_diagnosed(self):
        result = EXECUTOR.run_document(None, persist_failure=False)
        self.assertEqual(result.code, 1)
        self.assertEqual(result.signature[0], 'invalid_scenario')

if __name__ == '__main__':
    unittest.main(argv=[sys.argv[0]] + remaining)
