"""Small campuses with a closure, a new cohort and a return move."""
from itertools import product
import json
import re
from subprocess import run

from test_bed_cycles import instance


def check_closure(exe, checker, work):
    src, start, result = [work / n for n in ("closure.json", "start.json", "result.json")]
    years = [2031, 2032, 2033, 2034]

    def score(path):
        p = run([checker, src, path], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", p.stdout + p.stderr)[1])

    def write(path, a, b, c, x, y):
        placements = [dict(a="P", b="P"), dict(a=a, b=b),
                      dict(a=a, b=b, c=c), dict(a=x, b=y)]
        path.write_text(json.dumps(dict(case_id=data["case_id"], years=[
            dict(year=t, placements=row) for t, row in zip(years, placements)])))

    for mode in ("return", "fixed", "limited", "group"):
        rooms = dict(P=2, Q=2, L=2, R=2)
        terms = {i: (2031, 2035) for i in "ab"}
        terms["c"] = (2033, 2034)
        data = instance(mode, rooms, terms, years, {}, {t: {} for t in years},
                        {i: {"keep_roommate": True} for i in "ab"})
        for student in data["students"].values():
            student["department"] = "Art"
        data["rooms"].update(L="Y", R="Y")
        data["buildings"]["X"]["floors"] = {"1": [["P", "Q"]]}
        data["buildings"]["Y"] = dict(temporary=True, gender="F", floors={"1": [["L", "R"]]})
        data["max_moves_per_resident"] = 2
        data["weights"].update(lost_roommate=14, repeated_move=3)
        for k, year in enumerate(data["years"]):
            for key in ["reserve", "minimum_vacancy", "standby_beds", "ready_room_target"]:
                year[key]["Y"] = 0
            year["beds"] = dict(P=0, Q=0) if k in (1, 2) else dict(L=0, R=0)
            year["move_budget"] = 2
        if mode == "fixed":
            data["years"][2]["fixed"] = {"b": "R", "c": "R"}
        if mode == "limited":
            data["years"][2]["beds"]["L"] = 1
            data["years"][3]["fixed"] = {"a": "P", "b": "Q"}
        if mode == "group":
            data["years"][2]["roommate_groups"] = [["b", "c"]]
        src.write_text(json.dumps(data))
        write(start, "L", "R", "R", "P", "Q")
        costs = []
        for a, b, c, x, y in product("LR", "LR", "LR", "PQ", "PQ"):
            if a == b == c:
                continue
            if mode == "fixed" and (b != "R" or c != "R"):
                continue
            if mode == "limited" and ((a+b+c).count("L") > 1 or x+y != "PQ"):
                continue
            if mode == "group" and b != c:
                continue
            write(result, a, b, c, x, y)
            costs.append(score(result))
        for seed in [11, 19, 37]:
            run([exe, src, start, result, str(seed), "10000", work / "stop", "2032", "Y"],
                check=True, capture_output=True)
            assert score(result) == min(costs), (mode, seed, score(result), min(costs))
        print("Closure", mode, score(start), "->", min(costs))
