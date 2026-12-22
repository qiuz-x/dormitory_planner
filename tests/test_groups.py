"""Small tests for a whole department leaving a floor and preserving roommates."""
from subprocess import run
import json
import re

from test_bed_cycles import instance


def check_groups(evacuate, reunion, checker, work, roster, cycles):
    src, start, result = (work / name for name in ("groups.json", "before.json", "after.json"))

    def score(path):
        p = run([checker, src, path], text=True, capture_output=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", p.stdout + p.stderr)[1])

    def solve(s, initial, program, args):
        for person in s["students"].values():
            person["department"] = "History"
        s["max_moves_per_resident"] = 1
        for y in s["years"]:
            y["move_budget"] = 4
        src.write_text(json.dumps(s))
        rows = [dict(year=y["year"], placements=p) for y, p in zip(s["years"], initial)]
        start.write_text(json.dumps(dict(case_id=s["case_id"], years=rows)))
        before = score(start)
        run([program, src, start, result, *map(str, args)], check=True)
        after = score(result)
        print(s["case_id"], before, "->", after, flush=True)
        assert before >= after
        return before, after

    # Moving just one of c and d breaks an offer without saving a floor.
    s = instance("leave-floor", {"A": 2, "B": 2, "C": 2, "Z": 4},
                 {i: (2030, 2032) for i in "abcd"}, [2031], dict.fromkeys("abcd", "Z"),
                 {2031: {"c": "C", "d": "C"}}, {})
    s["years"][0].update(fixed={}, beds={"Z": 0})
    s["buildings"]["X"]["floors"] = {"1": [["A", "B"]], "2": [["C"]], "3": [["Z"]]}
    s["weights"]["extra_department_floor"] = 35
    initial = [dict(a="A", b="B", c="C", d="C")]
    args = [17, 4, 18, 12, 0, 2]
    assert solve(s, initial, evacuate, args) == (39, 20)
    s["case_id"] = "leave-floor-rejected"
    s["weights"]["extra_department_floor"] = 5
    assert solve(s, initial, evacuate, args) == (9, 9)

    # The second year is fixed. Only changing year one can keep a roommate.
    s = instance("revisit-previous", dict.fromkeys("ABCD", 2),
                 {i: (2031, 2033) for i in "abcd"}, [2031, 2032], {},
                 {2031: {}, 2032: {}}, {"a": {"keep_roommate": True}})
    initial = [dict(a="A", b="A", c="B", d="B"), dict(a="C", b="D", c="C", d="D")]
    s["weights"]["lost_roommate"] = 14
    s["years"][0]["beds"] = {"C": 0, "D": 0}
    s["years"][1].update(beds={"A": 0, "B": 0}, fixed=initial[1])
    assert solve(s, initial, reunion, [17]) == (18, 5)
    # The vacancy-cycle estimate should see the later loss as well.
    assert solve(s, initial, cycles, [23, 2]) == (18, 5)
    s["case_id"] = "reunite-after"
    s["years"][0]["fixed"] = initial[0]
    s["years"][1]["fixed"] = {}
    assert solve(s, initial, reunion, [17]) == (18, 4)

    # In the repaired plan a and b share a room in both years.
    final = [initial[0], dict(a="C", b="C", c="D", d="D")]
    rows = [dict(year=y["year"], placements=p) for y, p in zip(s["years"], final)]
    start.write_text(json.dumps(dict(case_id=s["case_id"], years=rows)))
    assert score(start) == 4
    run([roster, src, start], check=True)
