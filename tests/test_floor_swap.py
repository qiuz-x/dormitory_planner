"""Compare the floor assignment against complete enumeration on small campuses."""
from itertools import permutations
import json
from subprocess import run
import re

from test_bed_cycles import instance


def check_floor_swap(exe, checker, work):
    src, start, out = [work / f for f in ("floors.json", "start.json", "out.json")]
    years = [2031, 2032, 2033]

    def write(path, a, b):
        rows = [dict(year=years[0], placements={})]
        for t in years[1:]:
            rows.append(dict(year=t, placements=dict(a=a, b=a, c=b)))
        path.write_text(json.dumps(dict(case_id=data["case_id"], years=rows)))

    def score(path):
        p = run([checker, src, path], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", p.stdout + p.stderr)[1])

    for mode in ("swap", "fixed", "limited", "access", "unequal"):
        caps = dict(A=2, B=2, C=2, D=2)
        if mode == "unequal":
            caps["E"] = 2
        terms = {i: (2032, 2034) for i in "abc"}
        offers = {2031: {}, 2032: {"a": "D"}, 2033: {"c": "A"}}
        data = instance(mode, caps, terms, years, {}, offers, {})
        data["buildings"]["X"]["floors"] = {"1": [["A", "B"]], "2": [["C", "D"]]}
        if mode == "unequal":
            data["buildings"]["X"]["floors"]["2"].append(["E"])
        for i in "abc":
            data["students"][i]["department"] = "History"
        first, mid, last = data["years"]
        first["beds"] = dict.fromkeys(caps, 0)
        mid["roommate_groups"] = [["a", "b"]]
        if mode == "fixed":
            mid["fixed"] = {"c": "C"}
        if mode == "limited":
            last["beds"] = {"D": 1}
        if mode == "access":
            data["step_free_rooms"] = ["A", "C"]
            data["needs_step_free"] = ["a"]
        src.write_text(json.dumps(data))
        write(start, "A", "C")
        best = score(start)
        for a, b in permutations(caps, 2):
            if (a in "AB") == (b in "AB"):
                continue
            if mode == "fixed" and b != "C":
                continue
            if mode == "limited" and a == "D":
                continue
            if mode == "access" and a not in ("A", "C"):
                continue
            write(out, a, b)
            best = min(best, score(out))
        run([exe, src, start, out, "1", "2", work / "stop"], check=True, capture_output=True)
        assert score(out) == best, mode
    print("Floor swap passed 5 exhaustive cases")
