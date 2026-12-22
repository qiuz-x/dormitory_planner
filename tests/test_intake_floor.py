"""Move an intake without separating a pair or disturbing a confirmed offer."""
import json
import re
from subprocess import run

from test_bed_cycles import instance


def check_intake_floor(exe, checker, work):
    src, start, out = (work / f for f in ("intake.json", "start.json", "out.json"))

    def write(path, pair, single):
        row = dict(a=pair, b=pair, c=single, d="A")
        plan = dict(case_id=data["case_id"], years=[dict(year=2031, placements=row)])
        path.write_text(json.dumps(plan))

    def score(path):
        p = run([checker, src, path], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", p.stdout + p.stderr)[1])

    for mode in ("mixed", "access", "fixed", "limit", "notice"):
        cap = dict(A=3, B=2, C=2, D=2)
        if mode == "limit":
            cap["A"] = 2
        spans = {i: (2031, 2032) for i in "abc"}
        spans["d"] = (2030, 2032)
        offers = {"c": "B"}
        if mode == "notice":
            offers["a"] = "C"
        data = instance(mode, cap, spans, [2031], {"d": "A"}, {2031: offers},
                        {"a": {"academic_company": "different_department"}})
        data["buildings"]["X"]["floors"] = {"1": [["A", "B"]], "2": [["C", "D"]]}
        for i in "abc":
            data["students"][i]["department"] = "Math"
        data["years"][0]["roommate_groups"] = [["a", "b"]]
        data["step_free_rooms"] = ["C"] if mode == "access" else ["A", "C"]
        data["needs_step_free"] = ["b"]
        if mode == "fixed":
            data["years"][0]["fixed"] = {"a": "C", "d": "A"}
        src.write_text(json.dumps(data))
        write(start, "C", "B")
        best = score(start)
        for pair in data["step_free_rooms"]:
            if pair == "A" and mode in ("fixed", "notice", "limit"):
                continue
            write(out, pair, "B")
            best = min(best, score(out))
        for seed in [7, 23]:
            for args in [["1", "Math"], ["3"]]:
                run([exe, src, start, out, str(seed), "16000", work / "stop", "2031",
                     "X", "1.5", *args], check=True, capture_output=True)
                assert score(out) == best, (mode, seed, args)
    print("Intake floor passed 5 cases in both modes")
