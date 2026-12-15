"""Make a feasible practice scenario with a different roster and office priorities."""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import random


def variant(scenario, seed):
    rng = random.Random(seed)
    fingerprint = sha256(f"{scenario['case_id']}/{seed}".encode()).hexdigest()[:16]
    scenario["case_id"] = "practice-" + fingerprint
    recorded = set(scenario["previous"])
    for autumn in scenario["years"]:
        for field in ("transfers", "fixed", "offered", "building_requests"):
            recorded.update(autumn.get(field, {}))
        for group in autumn.get("roommate_groups", []):
            recorded.update(group)
    recorded.update(scenario.get("needs_step_free", []))
    for pair in scenario.get("peer_links", []):
        recorded.update(pair)
    candidates = sorted(scenario["students"].keys() - recorded)
    for student in rng.sample(candidates, min(3, len(candidates))):
        del scenario["students"][student]
        scenario.get("resident_survey", {}).pop(student, None)
    for key, value in scenario["weights"].items():
        if value:
            scenario["weights"][key] = rng.randint(1, min(1000, value * 2))
    for autumn in scenario["years"]:
        for request in autumn.get("building_requests", {}).values():
            request["priority"] = rng.randint(1, 5)
        open_beds = Counter()
        for room, block in scenario["rooms"].items():
            open_beds[block] += autumn["beds"].get(room, scenario["room_capacity"].get(room, 4))
        closed = [r for r, n in autumn["beds"].items() if n == 0 and open_beds[scenario["rooms"][r]] > 0
                  and not scenario["buildings"][scenario["rooms"][r]]["temporary"]]
        for room in rng.sample(closed, min(3, len(closed))):
            del autumn["beds"][room]
            block = scenario["rooms"][room]
            open_beds[block] += scenario["room_capacity"].get(room, 4)
            for field in ("minimum_vacancy", "reserve"):
                autumn[field][block] = (open_beds[block] * autumn["rates_bp"][field] + 9999) // 10000
    return scenario


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--seed", type=int, required=True)
    args = parser.parse_args()
    if args.input.resolve() == args.output.resolve():
        parser.error("Choose a different path for the practice input")
    args.output.write_text(json.dumps(variant(json.loads(args.input.read_bytes()), args.seed), ensure_ascii=False), encoding="utf-8")
