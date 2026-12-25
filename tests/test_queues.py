"""Two queues in full rooms. No single swap gives a strict improvement."""
import itertools
import json
import re
import subprocess

from test_bed_cycles import instance


def check_queues(exe, checker, work):
    rooms = "ABCDEFGH"
    ids = [d + str(k) for d in "ab" for k in range(len(rooms))]
    surveys = {i: {"academic_company": "different_department"} for i in ids}
    scenario = instance("queues", dict.fromkeys(rooms, 2),
                        {i: (2031, 2033) for i in ids}, [2031, 2032],
                        {}, {2031: {}, 2032: {}}, surveys)
    scenario["weights"].update(academic_mismatch=10, intake_order_break=7)
    for i in ids:
        scenario["students"][i]["department"] = i[0]
    first = {i: rooms[(int(i[1]) + 3) % len(rooms)] for i in ids}

    def cost(p):
        breaks = sum(ord(p[d+str(k+1)]) - ord(p[d+str(k)]) not in (0, 1)
                     for d in "ab" for k in range(len(rooms)-1))
        same = sum(len({i[0] for i, r in p.items() if r == a}) == 1 for a in rooms)
        return 7 * breaks + 40 * same  # two residents in each of two years

    for i, j in itertools.combinations(ids, 2):
        p = dict(first)
        p[i], p[j] = p[j], p[i]
        assert cost(p) >= cost(first)

    src, start, end = [work / f"queues-{k}.json" for k in ("input", "start", "end")]
    src.write_text(json.dumps(scenario))
    rows = [dict(year=y, placements=first) for y in (2031, 2032)]
    start.write_text(json.dumps(dict(case_id="queues", years=rows)))

    def score(path):
        proc = subprocess.run([checker, src, path], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", proc.stdout + proc.stderr)[1])

    assert score(start) == cost(first) == 14
    for seed in (7, 23, 61):
        subprocess.run([exe, src, start, end, str(seed), "9", "64", "1"], check=True)
        assert score(end) == 0
    print("Two intake queues, two years, all seeds passed")


def check_guided(exe, checker, work):
    # Two full floors with one bed per room. Moves between years are
    # forbidden. Every feasible plan is one permutation for both years.
    rooms = "ABCDEFGH"
    residents = rooms.lower()
    s = instance("ordered", dict.fromkeys(rooms, 1),
                 {i: (2031, 2033) for i in residents}, [2031, 2032],
                 {}, {2031: {}, 2032: {}}, {})
    s["buildings"]["X"]["floors"] = {"1": [list("ABCD")], "2": [list("EFGH")]}
    s["weights"].update(intake_order_break=7, extra_department_floor=35)
    for x in s["students"].values():
        x["department"] = "History"

    def cost(p):
        cuts = sum(ord(a) + 1 != ord(b) or a == "D" for a, b in zip(p, p[1:]))
        return 70 + 7 * cuts

    optimum = min(cost(p) for p in itertools.permutations(rooms))
    src, start, end = [work / f"guided-{k}.json" for k in ("input", "start", "end")]
    src.write_text(json.dumps(s))
    places = dict(zip(residents, "AEBFCGDH"))
    rows = [dict(year=y, placements=places) for y in (2031, 2032)]
    start.write_text(json.dumps(dict(case_id="ordered", years=rows)))

    def score(path):
        proc = subprocess.run([checker, src, path], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", proc.stdout + proc.stderr)[1])

    assert score(start) == 119 and optimum == 77
    for seed in (7, 23, 61):
        subprocess.run([exe, src, start, end, str(seed), "9", "400", "15", "600", "2"], check=True)
        assert score(end) == optimum
        subprocess.run([exe, src, start, end, str(seed), "history", "400", "250", "30", "2"], check=True)
        assert score(end) == optimum
    reference = work / "guided-reference.json"
    other = dict(zip(residents, "ACBDEFGH"))
    rows = [dict(year=y, placements=other) for y in (2031, 2032)]
    reference.write_text(json.dumps(dict(case_id="ordered", years=rows)))
    assert optimum < score(reference) < score(start)
    subprocess.run([exe, src, start, end, "23", "9", "400", "15", "600", "2", reference], check=True)
    assert score(end) == optimum
    print("Guided search, reference search and late acceptance reached the enumerated minimum", optimum)
