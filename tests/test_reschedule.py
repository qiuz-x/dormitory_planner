"""Check an entire three-year schedule against exhaustive enumeration."""
from itertools import product
import json
import re
from subprocess import run

from test_bed_cycles import instance


def check_reschedule(exe, checker, work):
    source, start, result = [work / name for name in ("case.json", "before.json", "after.json")]
    years = [2031, 2032, 2033]

    def score(path):
        proc = run([checker, source, path], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", proc.stdout + proc.stderr)[1])

    for mode in ("free", "fixed", "offered", "access", "longer"):
        # Student b can join a, but their second year in A would force
        # the repair to the last year. Student c must then go to B.
        terms = {"a": (2031, 2032), "b": (2031, 2033), "c": (2033, 2034)}
        if mode == "longer":
            terms["b"] = (2031, 2034)
        data = instance("repair-" + mode, {"A": 2, "B": 2}, terms, years, {},
                        {t: {} for t in years}, {"a": {"academic_company": "same_department"}})
        for person in data["students"].values():
            person["department"] = "Art"
        data["weights"].update(academic_mismatch=6, changed_offer=8, deferred_repair=100)
        data["years"][0]["fixed"] = {"a": "A"}
        if mode in ("fixed", "offered"):
            data["years"][2][mode] = {"c": "A"}
        if mode == "access":
            data.update(needs_step_free=["c"], step_free_rooms=["A"])
        data["repair_windows"] = [dict(id="job", rooms=["A"], first_year=2032, last_year=2033)]
        source.write_text(json.dumps(data))

        def write(path, room_b, room_c):
            rows = [dict(a="A", b=room_b), dict(b=room_b), dict(c=room_c)]
            if mode == "longer":
                rows[-1]["b"] = room_b
            path.write_text(json.dumps(dict(case_id=data["case_id"], years=[
                dict(year=t, placements=row) for t, row in zip(years, rows)])))

        write(start, "B", "A")
        costs = []
        for b, c in product("AB", repeat=2):
            if c == "B" and mode in ("fixed", "access"):
                continue
            write(result, b, c)
            costs.append(score(result))
        for seed in [7, 23, 61]:
            run([exe, source, start, result, str(seed), "800", work / "stop"], check=True)
            assert score(result) == min(costs)
        print("Reschedule", mode, score(start), "->", min(costs))
