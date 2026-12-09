#!/usr/bin/env python3
"""Schema, fixture, gameplay, and diagnostics checks for declarative scenarios."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
from scenario_format import ScenarioFormatError, compile_scenario, load_scenario

parser = argparse.ArgumentParser()
parser.add_argument('--build-dir', type=Path, required=True)
args, remaining = parser.parse_known_args()
ROOT = Path(__file__).resolve().parents[1]
BUILD = args.build_dir.resolve()

class ScenarioTests(unittest.TestCase):
    def execute(self, value, success=True):
        with tempfile.TemporaryDirectory(prefix='umoria-schema-') as directory:
            path = Path(directory) / 'scenario.json'
            path.write_text(json.dumps(value), encoding='utf-8')
            process = subprocess.run([sys.executable, str(ROOT / 'tests/run_scenario.py'),
                                      '--build-dir', str(BUILD), '--scenario', str(path)],
                                     text=True, capture_output=True, timeout=20)
        records = [json.loads(line) for line in process.stdout.splitlines()]
        if success:
            self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
            return records[-1]['state']
        self.assertEqual(process.returncode, 1, process.stdout + process.stderr)
        artifact = Path(json.loads(process.stderr.splitlines()[-1])['artifacts'])
        self.assertEqual(artifact.parent, BUILD / 'scenario-failures')
        self.addCleanup(shutil.rmtree, artifact)
        self.assertTrue((artifact / 'scenario.json').exists())
        return records[-1], artifact

    def test_schema_rejects_mistakes_before_execution(self):
        invalid = [
            [], {'playre': {}}, {'player': {'hp': True}}, {'player': {'unknown': 1}},
            {'player': {'position': [1]}}, {'player': {'inventory': [{'kind': 'ration', 'count': 0}]}},
            {'player': {'inventory': [{'kind': 'ration\nstep'}]}},
            {'monsters': [{'kind': 'giant_white_centipede'}]},
            {'options': {'roguelike': 1}}, {'actions': [{'step': 1}]},
            {'actions': [{'step': True, 'snapshot': True}]}, {'actions': [{'run': 5}]},
            {'expect': {'inventory': {'ration': False}}}, {'expect': {'running': 1}},
            {'terrain': [{'at': [8, 22], 'kind': 'floor'}, {'at': [8, 22], 'kind': 'wall'}]},
        ]
        for value in invalid:
            with self.subTest(value=value), self.assertRaises(ScenarioFormatError):
                compile_scenario(value)

    def test_invalid_maps_fail_before_execution(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'map.txt'
            for content in ('#@@#\n', '#?.#\n', '####\n'):
                with self.subTest(content=content):
                    path.write_text(content)
                    result, _ = self.execute({'fixture': str(path)}, success=False)
                    self.assertIn('Invalid map', result['error'])

    def test_duplicate_json_fields_are_errors(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'duplicate.json'
            path.write_text('{"player":{"hp":2,"hp":3}}')
            with self.assertRaisesRegex(ScenarioFormatError, 'duplicate'):
                load_scenario(path)

    def test_potion_is_consumed_and_heals(self):
        scenario = load_scenario(ROOT / 'tests/scenarios/healing-potion.json')
        state = self.execute(scenario)
        self.assertEqual(state['player']['hp'], 30)
        self.assertFalse(any(item['count'] for item in state['inventory']))
        self.assertIn('Healing', ' '.join(state['messages']))

    def test_inventory_sorting_merging_and_weight(self):
        state = self.execute({'player': {'inventory': [
            {'kind': 'ration', 'count': 2}, {'kind': 'healing_potion'}, {'kind': 'ration', 'count': 3}]},
            'expect': {'inventory_stacks': 2, 'inventory_count': 6, 'inventory': {'ration': 5, 'healing_potion': 1}}})
        packed = [item for item in state['inventory'] if item['count']]
        self.assertEqual([item['count'] for item in packed], [5, 1])

    def test_floor_pickup_updates_inventory_and_tile(self):
        state = self.execute({'objects': [{'kind': 'ration', 'at': [8, 22], 'count': 2}],
            'actions': [{'keys': '6'}, {'step': True}],
            'expect': {'position': [8, 22], 'inventory': {'ration': 2},
                       'objects': [{'at': [8, 22], 'absent': True}]}})
        self.assertEqual(state['dungeon']['tiles'][8 * 66 + 22]['treasure'], 0)

    def test_monsters_and_floor_references(self):
        state = self.execute(load_scenario(ROOT / 'tests/scenarios/world-state.json'))
        monster = state['monsters'][0]
        self.assertEqual((monster['y'], monster['x'], monster['hp']), (8, 25, 9))
        self.assertEqual(state['dungeon']['tiles'][8 * 66 + 25]['creature'], monster['id'])
        self.assertNotEqual(state['dungeon']['tiles'][8 * 66 + 23]['treasure'], 0)
        self.assertEqual((state['objects'][0]['y'], state['objects'][0]['x'], state['objects'][0]['count']), (8, 23, 4))
        self.assertEqual(state['dungeon']['tiles'][8 * 66 + 21]['creature'], 0)
        self.assertEqual(state['dungeon']['tiles'][9 * 66 + 22]['creature'], 1)

    def test_seeded_scenarios_reproduce_state(self):
        scenario = load_scenario(ROOT / 'tests/scenarios/world-state.json')
        self.assertEqual(self.execute(scenario), self.execute(scenario))

    def test_door_option_changes_running_behavior(self):
        scenario = load_scenario(ROOT / 'tests/scenarios/open-door.json')
        self.assertEqual(self.execute(scenario)['player']['x'], 24)
        scenario['options'] = {'run_ignore_doors': True}
        scenario['expect']['position'] = [8, 28]
        self.assertEqual(self.execute(scenario)['player']['x'], 28)

    def test_invalid_worlds_fail_with_replay(self):
        invalid = [
            {'player': {'hp': 21}},
            {'player': {'position': [-1, 999]}},
            {'player': {'inventory': [{'kind': 'unknown_item'}]}},
            {'objects': [{'kind': 'closed_door', 'at': [8, 21]}]},
            {'objects': [{'kind': 'ration', 'at': [8, 23]}, {'kind': 'ration', 'at': [8, 23]}]},
            {'monsters': [{'kind': 'giant_white_centipede', 'at': [8, 21]}]},
            {'monsters': [{'kind': 'unknown_monster', 'at': [8, 23]}]},
            {'terrain': [{'at': [8, 21], 'kind': 'wall'}]},
        ]
        for value in invalid:
            with self.subTest(value=value):
                result, artifact = self.execute(value, success=False)
                self.assertIn('Invalid fixture', result['error'])
                for name in ('scenario.txt', 'scenario-map.txt', 'failure-state.json', 'failure-screen.txt', 'failure-trace.txt'):
                    self.assertTrue((artifact / name).exists(), name)

    def test_structured_assertion_diff(self):
        result, artifact = self.execute({'player': {'hp': 17}, 'expect': {'hp': 19}}, success=False)
        self.assertEqual(result['assertion'], {'field': 'player.hp', 'expected': 19, 'actual': 17})
        self.assertEqual(json.loads((artifact / 'failure-state.json').read_text())['player']['hp'], 17)
        self.assertIn('setup player hp 17', (artifact / 'scenario.txt').read_text())

    def test_message_diff_contains_observed_messages(self):
        result, _ = self.execute({'expect': {'message_contains': 'impossible message'}}, success=False)
        self.assertEqual(result['assertion']['field'], 'message_contains')
        self.assertIsInstance(result['assertion']['actual'], list)

    def test_schema_failure_also_retains_original(self):
        result, artifact = self.execute({'player': {'hp': True}}, success=False)
        self.assertIn('$.player.hp', result['error'])
        self.assertEqual(json.loads((artifact / 'scenario.json').read_text()), {'player': {'hp': True}})

if __name__ == '__main__':
    unittest.main(argv=[sys.argv[0]] + remaining)
