#!/usr/bin/env python3
"""Verify parity between CMake test registrations and C++ scenario implementations."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parent
CMAKE = ROOT / "CMakeLists.txt"


def extract_gameplay_registered(cmake_text: str) -> set[str]:
    registered = set()
    # foreach (scenario ... ) before add_headless_test(gameplay.${scenario}
    m = re.search(
        r"foreach\s*\(scenario\s+([^)]+)\)\s+add_headless_test\(gameplay\.\$\{scenario\}",
        cmake_text,
        re.S,
    )
    if m:
        for tok in m.group(1).split():
            if not tok.startswith("#"):
                registered.add(tok)
    for m2 in re.finditer(r"add_headless_test\(gameplay\.([^\s]+)\s+umoria_gameplay_tests\s+([^\s\)]+)\)", cmake_text):
        if "${" not in m2.group(2):
            registered.add(m2.group(2))
    return registered


def main() -> int:
    cmake_text = CMAKE.read_text(encoding="utf-8")
    registered_gameplay = extract_gameplay_registered(cmake_text)
    if not registered_gameplay:
        print("Failed to extract registered gameplay scenarios from tests/CMakeLists.txt", file=sys.stderr)
        return 1

    gameplay_sources = sorted((ROOT / "gameplay").glob("gameplay_*.cpp"))
    gameplay_text = "\n".join(p.read_text(encoding="utf-8") for p in gameplay_sources)

    literal_names = set(re.findall(r'name\s*==\s*"([^"]+)"', gameplay_text))
    missing_from_cmake = sorted(n for n in literal_names if n not in registered_gameplay)
    # Every registered gameplay scenario must appear as a literal, prefix, or dynamic pattern in C++
    missing_from_cpp = []
    for sc in sorted(registered_gameplay):
        if f'"{sc}"' in gameplay_text:
            continue
        # Handle parameterized scenario groups like wizard-character-adjustment-cancel-N,
        # wizard-create-object-cancel-N, scroll-curse-armor-*, scroll-enchant-armor-cursed-*
        if any(
            sc.startswith(prefix)
            for prefix in (
                "wizard-character-adjustment-cancel-",
                "wizard-create-object-cancel-",
                "scroll-curse-armor-",
                "scroll-enchant-armor-cursed-",
                "store-sell-ration-",
                "store-magic",
                "tunnel-granite",
            )
        ):
            continue
        missing_from_cpp.append(sc)

    errors = []
    if missing_from_cmake:
        errors.append(f"Orphaned literal gameplay scenarios not registered in CMakeLists.txt: {missing_from_cmake}")
    if missing_from_cpp:
        errors.append(f"Registered gameplay scenarios not found in gameplay_*.cpp: {missing_from_cpp}")

    # Dispatchers in these suites use literal scenario names. The platform
    # conditional unit append is part of the complete registration set.
    for label, cpp_file in [
        ("unit", "unit/unit_tests.cpp"),
        ("headless", "headless/headless_tests.cpp"),
        ("builder", "headless/builder_tests.cpp"),
        ("invariant", "headless/invariant_tests.cpp"),
        ("soak", "soak/soak_tests.cpp"),
    ]:
        if label == "unit":
            groups = re.findall(r"(?:set\(unit_scenarios|list\(APPEND unit_scenarios)\s+([^)]+)\)", cmake_text)
        else:
            groups = re.findall(
                rf"foreach\s*\(scenario\s+([^)]+)\)\s+add_headless_test\({label}\.",
                cmake_text,
            )
        registered = [name for group in groups for name in group.split()]
        if not registered:
            errors.append(f"Could not find {label} scenario list in tests/CMakeLists.txt")
            continue
        if len(registered) != len(set(registered)):
            errors.append(f"Duplicate {label} scenario registration")
        implemented = set(re.findall(r'name\s*==\s*"([^"]+)"', (ROOT / cpp_file).read_text(encoding="utf-8")))
        for name in sorted(set(registered) - implemented):
            errors.append(f"Registered {label}.{name} missing from {cpp_file}")
        for name in sorted(implemented - set(registered)):
            errors.append(f"Implemented {label}.{name} missing from CMakeLists.txt")

    if errors:
        for err in errors:
            print(err, file=sys.stderr)
        return 1

    print(f"PASS test-registration ({len(registered_gameplay)} gameplay scenarios verified)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
