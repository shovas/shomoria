"""Validate declarative JSON and compile it to the portable C++ driver protocol."""
import json
from pathlib import Path
import re

PLAYER_FIELDS = {'max_hp', 'hp', 'gold', 'level', 'food', 'poisoned', 'blind', 'confused', 'paralysis'}
OPTIONS = {'roguelike', 'run_ignore_doors', 'random_monsters'}

class ScenarioFormatError(ValueError):
    pass

def error(path, message):
    raise ScenarioFormatError(f'{path}: {message}')

def obj(value, path, allowed):
    if type(value) is not dict:
        error(path, 'expected an object')
    unknown = set(value) - set(allowed)
    if unknown:
        error(path, 'unknown fields: ' + ', '.join(sorted(unknown)))
    return value

def sequence(value, path):
    if type(value) is not list:
        error(path, 'expected an array')
    return value

def integer(value, path, minimum=-2147483648, maximum=2147483647):
    if type(value) is not int or not minimum <= value <= maximum:
        error(path, f'expected an integer between {minimum} and {maximum}')
    return value

def boolean(value, path):
    if type(value) is not bool:
        error(path, 'expected true or false')
    return int(value)

def text(value, path):
    if type(value) is not str or not value:
        error(path, 'expected a nonempty string')
    return value

def kind(value, path):
    value = text(value, path)
    if not re.fullmatch(r'[a-z][a-z0-9_]*(?::[0-9]+)?', value):
        error(path, 'expected a kind name or item:N/creature:N')
    return value

def position(value, path):
    sequence(value, path)
    if len(value) != 2:
        error(path, 'expected [row, column]')
    return [integer(v, f'{path}[{i}]') for i, v in enumerate(value)]

def required(value, field, path):
    if field not in value:
        error(path, 'missing field: ' + field)
    return value[field]

def reject_duplicates(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ScenarioFormatError('duplicate JSON field: ' + key)
        result[key] = value
    return result

def load_scenario(path):
    with Path(path).open(encoding='utf-8') as stream:
        return json.load(stream, object_pairs_hook=reject_duplicates)

def compile_scenario(document):
    root = obj(document, '$', {'fixture', 'seed', 'player', 'terrain', 'objects', 'monsters', 'options', 'actions', 'expect', 'check_invariants', 'check_replay'})
    fixture = text(root.get('fixture', 'corridor.txt'), '$.fixture')
    lines = []
    if 'seed' in root:
        lines.append(f"setup seed {integer(root['seed'], '$.seed', 1)}")
    player = obj(root.get('player', {}), '$.player', PLAYER_FIELDS | {'position', 'inventory'})
    # max_hp precedes hp; lowering the maximum clamps the default current HP.
    for field in ['max_hp'] + sorted(PLAYER_FIELDS - {'max_hp'}):
        if field in player:
            lines.append(f"setup player {field} {integer(player[field], '$.player.' + field)}")
    terrain = []
    occupied_terrain = set()
    for i, entry in enumerate(sequence(root.get('terrain', []), '$.terrain')):
        path = f'$.terrain[{i}]'
        obj(entry, path, {'at', 'kind', 'lit'})
        y, x = position(required(entry, 'at', path), path + '.at')
        feature = kind(required(entry, 'kind', path), path + '.kind')
        if (y, x) in occupied_terrain:
            error(path, 'duplicate terrain position')
        occupied_terrain.add((y, x))
        terrain.append((feature in {'wall', 'boundary', 'blocked_floor'}, f"setup terrain {y} {x} {feature} {boolean(entry.get('lit', True), path + '.lit')}"))
    lines.extend(line for blocked, line in terrain if not blocked)
    if 'position' in player:
        y, x = position(player['position'], '$.player.position')
        lines.append(f'setup position {y} {x}')
    lines.extend(line for blocked, line in terrain if blocked)
    for i, entry in enumerate(sequence(player.get('inventory', []), '$.player.inventory')):
        path = f'$.player.inventory[{i}]'
        obj(entry, path, {'kind', 'count', 'identified'})
        item = kind(required(entry, 'kind', path), path + '.kind')
        count = integer(entry.get('count', 1), path + '.count', 1, 255)
        known = boolean(entry.get('identified', True), path + '.identified')
        lines.append(f'setup inventory {item} {count} {known}')
    for i, entry in enumerate(sequence(root.get('objects', []), '$.objects')):
        path = f'$.objects[{i}]'
        obj(entry, path, {'kind', 'at', 'count', 'identified'})
        item = kind(required(entry, 'kind', path), path + '.kind')
        y, x = position(required(entry, 'at', path), path + '.at')
        count = integer(entry.get('count', 1), path + '.count', 1, 255)
        known = boolean(entry.get('identified', True), path + '.identified')
        lines.append(f'setup object {item} {y} {x} {count} {known}')
    for i, entry in enumerate(sequence(root.get('monsters', []), '$.monsters')):
        path = f'$.monsters[{i}]'
        obj(entry, path, {'kind', 'at', 'hp', 'sleep'})
        creature = kind(required(entry, 'kind', path), path + '.kind')
        y, x = position(required(entry, 'at', path), path + '.at')
        hp = integer(entry.get('hp', 10), path + '.hp', 1, 32767)
        sleep = integer(entry.get('sleep', 0), path + '.sleep', 0, 32767)
        lines.append(f'setup monster {creature} {y} {x} {hp} {sleep}')
    options = obj(root.get('options', {}), '$.options', OPTIONS)
    for field, value in options.items():
        lines.append(f"setup option {field} {boolean(value, '$.options.' + field)}")
    lines.append('setup done')
    if boolean(root.get('check_invariants', False), '$.check_invariants'):
        lines.append('check-invariants')
    boolean(root.get('check_replay', False), '$.check_replay')
    for i, entry in enumerate(sequence(root.get('actions', []), '$.actions')):
        path = f'$.actions[{i}]'
        obj(entry, path, {'keys', 'run', 'step', 'advance', 'until_stopped', 'interrupt', 'expect', 'snapshot'})
        if len(entry) != 1:
            error(path, 'expected exactly one operation')
        operation, value = next(iter(entry.items()))
        if operation == 'keys':
            value = text(value, path + '.keys')
            if any(ord(ch) > 127 for ch in value):
                error(path, 'keys must be ASCII; escape control bytes in JSON')
            lines.append('keys ' + value.encode('ascii').hex())
        elif operation in {'step', 'snapshot'}:
            if value is not True:
                error(path, operation + ' must be true')
            lines.append(operation)
        elif operation == 'expect':
            lines.extend(compile_expect(value, path + '.expect'))
        else:
            value = integer(value, path + '.' + operation, 1)
            if operation == 'run' and (value > 9 or value == 5):
                error(path, 'run direction must be 1-9 except 5')
            lines.append(operation.replace('_', '-') + ' ' + str(value))
    lines.extend(compile_expect(root.get('expect', {}), '$.expect'))
    lines.append('snapshot')
    # The portable C++ protocol bounds line length too; validate before execution.
    if any(len(line) > 4094 for line in lines):
        error('$', 'an operation exceeds the 4094-byte protocol limit')
    return fixture, '\n'.join(lines) + '\n'

def compile_expect(value, path):
    obj(value, path, PLAYER_FIELDS | {'position', 'turn', 'running', 'inventory', 'inventory_count', 'inventory_stacks', 'message_contains', 'monsters', 'monster_count', 'objects', 'terrain'})
    lines = []
    for field, expected in value.items():
        field_path = path + '.' + field
        if field in PLAYER_FIELDS:
            lines.append(f'expect player {field} {integer(expected, field_path)}')
        elif field == 'position':
            y, x = position(expected, field_path)
            lines.append(f'expect position {y} {x}')
        elif field == 'running':
            lines.append(f'expect running {boolean(expected, field_path)}')
        elif field in {'turn', 'inventory_count', 'inventory_stacks', 'monster_count'}:
            lines.append(f'expect {field} {integer(expected, field_path)}')
        elif field == 'inventory':
            if type(expected) is not dict:
                error(field_path, 'expected kind-to-count object')
            for item, count in expected.items():
                lines.append(f'expect inventory {kind(item, field_path)} {integer(count, field_path, 0)}')
        elif field == 'message_contains':
            values = expected if type(expected) is list else [expected]
            for message in values:
                message = text(message, field_path)
                lines.append('expect message ' + message.encode('utf-8').hex())
        elif field in {'monsters', 'objects', 'terrain'}:
            for i, entry in enumerate(sequence(expected, field_path)):
                item_path = f'{field_path}[{i}]'
                allowed = {'at', 'kind'} | ({'hp', 'sleep', 'absent'} if field == 'monsters' else {'count', 'absent'} if field == 'objects' else set())
                obj(entry, item_path, allowed)
                y, x = position(required(entry, 'at', item_path), item_path + '.at')
                if 'absent' in entry:
                    if entry['absent'] is not True or set(entry) != {'at', 'absent'}:
                        error(item_path, 'absent must be true and used only with at')
                    operation = 'no_monster' if field == 'monsters' else 'no_object'
                    lines.append(f'expect {operation} {y} {x}')
                    continue
                item = kind(required(entry, 'kind', item_path), item_path + '.kind')
                operation = {'monsters': 'monster', 'objects': 'object', 'terrain': 'terrain'}[field]
                suffix = ' ' + str(integer(entry.get('count', 1), item_path + '.count', 0)) if field == 'objects' else ''
                lines.append(f'expect {operation} {y} {x} {item}{suffix}')
                if field == 'monsters':
                    for stat in ('hp', 'sleep'):
                        if stat in entry:
                            lines.append(f'expect monster_{stat} {y} {x} {integer(entry[stat], item_path + "." + stat)}')
    return lines
