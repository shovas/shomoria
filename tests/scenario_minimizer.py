"""Budgeted reduction of complete actions and fixtures with a stable failure oracle."""
import copy
import json
from generated_cases import InvalidCandidate, action_groups

class Minimizer:
    def __init__(self, probe, normalize, budget):
        self.probe, self.normalize, self.budget = probe, normalize, budget
        self.attempts = 0
        self.cache = set()

    def accept(self, candidate):
        if self.attempts >= self.budget:
            return None
        self.attempts += 1
        try:
            candidate = self.normalize(candidate)
        except (InvalidCandidate, ValueError):
            return None
        key = json.dumps(candidate, sort_keys=True)
        if key in self.cache:
            return None
        self.cache.add(key)
        return candidate if self.probe(candidate) else None

    def reduce_list(self, document, field, nested=False, grouped=False):
        def values(value):
            items = value.get('player', {}).get(field, []) if nested else value.get(field, [])
            return action_groups(items) if grouped else items
        granularity = 2
        while values(document) and self.attempts < self.budget:
            items = values(document)
            chunk = max(1, (len(items) + granularity - 1) // granularity)
            accepted = False
            for start in range(0, len(items), chunk):
                candidate = copy.deepcopy(document)
                remaining = items[:start] + items[start + chunk:]
                if grouped:
                    remaining = [action for group in remaining for action in group]
                if nested:
                    candidate.setdefault('player', {})[field] = remaining
                else:
                    candidate[field] = remaining
                result = self.accept(candidate)
                if result is not None:
                    document, accepted = result, True
                    granularity = max(2, granularity - 1)
                    break
            if not accepted:
                if chunk == 1:
                    break
                granularity = min(len(items), granularity * 2)
        return document

    def minimize(self, document):
        document = copy.deepcopy(document)
        # Repeat because removing actions can make an inventory item unnecessary,
        # and removing an entity can make otherwise-required terrain unnecessary.
        while self.attempts < self.budget:
            before = json.dumps(document, sort_keys=True)
            for field, nested, grouped in [('actions', False, True), ('objects', False, False),
                                           ('monsters', False, False), ('inventory', True, False), ('terrain', False, False)]:
                document = self.reduce_list(document, field, nested, grouped)
            if json.dumps(document, sort_keys=True) == before:
                break
        return document
