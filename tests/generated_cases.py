"""Seeded small worlds and independent oracles for generated command sequences."""
import copy
import hashlib
import random
from scenario_execution import ROOT

FAMILIES = ('movement', 'pickup', 'consumables', 'running', 'free-actions')
DIRECTIONS = {1: (1, -1), 2: (1, 0), 3: (1, 1), 4: (0, -1),
              6: (0, 1), 7: (-1, -1), 8: (-1, 0), 9: (-1, 1)}
ROGUE = dict(zip('bjn hlyku'.replace(' ', ''), (1, 2, 3, 4, 6, 7, 8, 9)))

class InvalidCandidate(ValueError):
    pass

def case_seed(seed, index):
    data = hashlib.sha256(f'umoria-generator-v1:{seed}:{index}'.encode()).digest()
    return int.from_bytes(data[:8], 'big')

def action_groups(actions):
    groups = []
    index = 0
    while index < len(actions):
        first = actions[index]
        if set(first) == {'keys'} and index + 1 < len(actions) and actions[index + 1] == {'step': True}:
            groups.append(actions[index:index + 2])
            index += 2
        elif set(first) == {'run'} and index + 1 < len(actions) and set(actions[index + 1]) == {'until_stopped'}:
            groups.append(actions[index:index + 2])
            index += 2
        else:
            raise InvalidCandidate('generated actions must remain complete command/advance pairs')
    return groups

def floors(document):
    name = document.get('fixture', 'corridor.txt')
    if name != 'corridor.txt':
        raise InvalidCandidate('generated models use the corridor base map')
    result = set()
    for y, line in enumerate((ROOT / 'tests/fixtures/corridor.txt').read_text().splitlines(), 7):
        for x, symbol in enumerate(line, 20):
            if symbol in '.@':
                result.add((y, x))
    for tile in document.get('terrain', []):
        at = tuple(tile['at'])
        if tile['kind'] in ('floor', 'corridor', 'dark_floor', 'light_floor'):
            result.add(at)
        else:
            result.discard(at)
    return result

def derive_properties(document, family):
    """Recompute the oracle after shrinking; never preserve stale final assertions."""
    value = copy.deepcopy(document)
    allowed = floors(value)
    start = tuple(value.get('player', {}).get('position', [8, 21]))
    if start not in allowed:
        raise InvalidCandidate('player is on removed terrain')
    positions = set()
    for item in value.get('objects', []):
        at = tuple(item['at'])
        if at not in allowed or at in positions:
            raise InvalidCandidate('object is on removed or occupied terrain')
        positions.add(at)
    for monster in value.get('monsters', []):
        at = tuple(monster['at'])
        if at not in allowed or at == start:
            raise InvalidCandidate('monster is on removed terrain or player')
    inventory = value.get('player', {}).get('inventory', [])
    groups = action_groups(value.get('actions', []))
    expect = value.setdefault('expect', {})
    position = start
    if family in ('movement', 'pickup'):
        counts = {}
        for item in inventory:
            counts[item['kind']] = counts.get(item['kind'], 0) + item.get('count', 1)
        objects = {tuple(item['at']): item for item in value.get('objects', [])}
        picked = set()
        for group in groups:
            key = group[0].get('keys')
            direction = ROGUE.get(key) if value.get('options', {}).get('roguelike') else int(key) if isinstance(key, str) and key in '12346789' else None
            if direction not in DIRECTIONS:
                raise InvalidCandidate('unsupported movement input')
            dy, dx = DIRECTIONS[direction]
            target = (position[0] + dy, position[1] + dx)
            if target in allowed:
                position = target
                if position in objects and position not in picked:
                    item = objects[position]
                    counts[item['kind']] = counts.get(item['kind'], 0) + item.get('count', 1)
                    picked.add(position)
        expect['inventory'] = {kind: counts.get(kind, 0) for kind in sorted({'ration'} | set(counts))}
        expect['inventory_count'] = sum(counts.values())
        expect['objects'] = [({'at': list(at), 'absent': True} if at in picked else
                              {'at': list(at), 'kind': item['kind'], 'count': item.get('count', 1)})
                             for at, item in objects.items()]
    elif family == 'consumables':
        if any(item['kind'] != 'healing_potion' for item in inventory):
            raise InvalidCandidate('consumable model requires only healing potions')
        count = sum(item.get('count', 1) for item in inventory)
        if any(group[0] != {'keys': 'qa'} for group in groups) or len(groups) > count:
            raise InvalidCandidate('removing potions would invalidate scripted prompt replies')
        count -= len(groups)
        player = value.get('player', {})
        expect['hp'] = player.get('max_hp', 20) if groups else player.get('hp', min(20, player.get('max_hp', 20)))
        expect['inventory'] = {'healing_potion': count}
        expect['inventory_count'] = count
    elif family == 'running':
        for group in groups:
            if group[0] != {'run': 6}:
                raise InvalidCandidate('running model is eastward in the corridor')
            blockers = set()
            for item in value.get('objects', []):
                if item['kind'] != 'open_door' or not value.get('options', {}).get('run_ignore_doors', False):
                    blockers.add(tuple(item['at']))
            blockers.update(tuple(monster['at']) for monster in value.get('monsters', []))
            # Fixtures keep interesting tiles at least two squares from the start.
            # Moria stops with an interesting tile newly adjacent, or at corridor end.
            x = position[1]
            while (position[0], x + 1) in allowed:
                x += 1
                if (position[0], x + 1) in blockers:
                    break
            position = (position[0], x)
        expect['running'] = False
    elif family == 'free-actions':
        if any(group[0].get('keys') not in ('8', ' ', '\x1b', '=\x1b', '~') for group in groups):
            raise InvalidCandidate('unsupported free action')
        if (start[0] - 1, start[1]) in allowed:
            raise InvalidCandidate('north must remain a wall for bump tests')
        expect['turn'] = 101 if groups else 100
        expect['poisoned'] = value.get('player', {}).get('poisoned', 0) - (1 if groups else 0)
    else:
        raise InvalidCandidate('unknown generator family')
    expect['monster_count'] = len(value.get('monsters', []))
    expect['position'] = list(position)
    return value

def generate_case(seed, index, max_actions=12):
    if not 2 <= max_actions <= 64:
        raise ValueError('max_actions must be between 2 and 64 for these bounded models')
    rng = random.Random(case_seed(seed, index))
    family = FAMILIES[index % len(FAMILIES)]
    value = {'fixture': 'corridor.txt', 'seed': rng.randint(1, 2147483647),
             'check_invariants': True, 'check_replay': True,
             'options': {'random_monsters': False, 'roguelike': False}, 'actions': []}
    count = rng.randint(2, max(2, max_actions))
    if family in ('movement', 'pickup'):
        value['terrain'] = [{'at': [y, x], 'kind': 'floor' if (y, x) in {(8, 21), (8, 22)} or rng.random() > .18 else 'wall'}
                            for y in range(8, 13) for x in range(21, 30)]
        value['options']['roguelike'] = rng.choice([False, True])
        if family == 'pickup':
            places = sorted(floors(value) - {(8, 21), (8, 22)})
            rng.shuffle(places)
            value['objects'] = [{'at': [8, 22], 'kind': 'ration', 'count': rng.randint(1, 3)}] + [
                {'at': list(at), 'kind': 'ration', 'count': rng.randint(1, 3)} for at in places[:rng.randint(0, 3)]]
            value['player'] = {'inventory': [{'kind': 'ration', 'count': rng.randint(1, 3)}]}
        keys = list(ROGUE) if value['options']['roguelike'] else list('12346789')
        prefix = ['l' if value['options']['roguelike'] else '6'] if family == 'pickup' else (['k', 'l'] if value['options']['roguelike'] else ['8', '6'])
        for key in prefix + [rng.choice(keys) for _ in range(count - len(prefix))]:
            value['actions'].extend([{'keys': key}, {'step': True}])
    elif family == 'consumables':
        count = min(count, 3)
        maximum = rng.randint(25, 80)
        value['player'] = {'max_hp': maximum, 'hp': maximum - rng.randint(5, 20),
                           'inventory': [{'kind': 'healing_potion', 'count': count + rng.randint(0, 2)}]}
        for _ in range(count):
            value['actions'].extend([{'keys': 'qa'}, {'step': True}])
    elif family == 'running':
        value['options']['run_ignore_doors'] = rng.choice([False, True])
        value['objects'] = [{'kind': rng.choice(['open_door', 'ration']), 'at': [8, rng.choice([25, 26])]}]
        if rng.choice([False, True]):
            value['monsters'] = [{'kind': 'grey_mushroom_patch', 'at': [8, 27], 'hp': 10, 'sleep': 32767}]
        value['actions'] = [{'run': 6}, {'until_stopped': 30}]
    else:
        value['player'] = {'max_hp': 40, 'hp': 40, 'poisoned': 3}
        for key in ['8', '=\x1b'] + [rng.choice(['8', ' ', '\x1b', '=\x1b', '~']) for _ in range(count - 2)]:
            value['actions'].extend([{'keys': key}, {'step': True}])
    return family, derive_properties(value, family)
