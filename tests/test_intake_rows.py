"""Compare two short intake lists with all possible assignments."""
from collections import Counter
from itertools import product
import json
import re
from subprocess import run

from test_bed_cycles import instance


def check_rows(exe, checker, work):
    src, start, result = [work / s for s in ("rows.json", "start.json", "result.json")]
    terms = {i: (2035, 2037) for i in "abcd"}

    def score(path):
        p = run([checker, src, path], text=True, capture_output=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", p.stdout + p.stderr)[1])

    def write(path, line):
        rows = [dict(year=y, placements=dict(zip(terms, line))) for y in [2035, 2036]]
        path.write_text(json.dumps(dict(case_id=data["case_id"], years=rows)))

    for mode in ("cross", "cross-peers", "cross-fixed", "cross-floor",
                 "company", "suite", "later", "fixed", "repair", "vacancy"):
        rooms = {"A": 2, "B": 2, "C": 3 if mode == "vacancy" else 1}
        if mode == "cross-fixed":
            rooms["C"] = 2
        data = instance("rows-" + mode, rooms, terms, [2035, 2036], {},
                        {2035: {}, 2036: {}}, {i: {"academic_company": "different_department"}
                                              for i in terms})
        data["buildings"]["X"]["floors"]["1"] = [["A", "B"], ["C"]]
        data["weights"].update(peer_distance=5, intake_order_break=7, academic_mismatch=6)
        for i in terms:
            data["students"][i]["department"] = "Art" if i in "ab" else "Mechanics"
        if mode == "suite":
            data["peer_links"] = [["a", "d"], ["b", "c"]]
            data["years"][0]["offered"] = {"a": "A"}
        if mode == "later":
            data["years"][1]["beds"] = {"A": 1}
        if mode == "fixed":
            data["years"][1]["fixed"] = {"d": "B"}
        if mode == "repair":
            data["repair_windows"] = [dict(id="heating", rooms=["C"], first_year=2035, last_year=2036)]
            data["weights"]["deferred_repair"] = 240
        if mode == "vacancy":
            data["weights"]["ready_room_shortfall"] = 16
            for year in data["years"]:
                year["ready_room_target"]["X"] = 1
        cross = mode.startswith("cross")
        if cross:
            data["buildings"]["X"]["floors"] = {"1": [["A", "B"]], "2": [["C"]]}
            data["resident_survey"] = {}
            for i in terms:
                data["students"][i]["department"] = "Art"
            if mode == "cross-floor":
                data["weights"]["extra_department_floor"] = 35
                data["weights"]["changed_offer"] = 16
                for year in data["years"]:
                    year["offered"] = {"b": "C"}
            if mode == "cross-peers":
                data["years"][1]["beds"] = {"A": 1}
                data["peer_links"] = [["b", "d"]]
            if mode == "cross-fixed":
                data["years"][1]["fixed"] = {"d": "C"}
        src.write_text(json.dumps(data))
        write(start, "CABC" if mode == "cross-fixed" else "ACBB")
        costs = []
        for line in product(rooms, repeat=len(terms)):
            count = Counter(line)
            if any(count[r] > rooms[r] for r in rooms):
                continue
            if mode in ("later", "cross-peers") and count["A"] > 1:
                continue
            if mode == "cross-fixed" and line[-1] != "C":
                continue
            if mode == "fixed" and line[-1] != "B":
                continue
            write(result, line)
            costs.append(score(result))
        for seed in [11, 19, 37]:
            args = ["all", "1"] if cross else []
            run([exe, src, start, result, str(seed), "3", work / "stop", *args],
                check=True, capture_output=True)
            actual = score(result)
            assert actual == min(costs), (mode, seed, actual, min(costs))
        print("Rows", mode, score(start), "->", min(costs))
    check_bridge(exe, checker, work)


def check_bridge(exe, checker, work):
    """A previous intake occupies the only bed between two consecutive IDs."""
    src, start, result = [work / s for s in ("bridge.json", "bridge-start.json", "bridge-out.json")]
    terms = {"a": (2036, 2037), "b": (2036, 2037), "c": (2035, 2037)}
    data = instance("bridge", {"A": 1, "B": 1, "C": 1}, terms, [2035, 2036], {},
                    {2035: {}, 2036: {}}, {})
    data["buildings"]["X"]["floors"] = {"1": [["A", "B"], ["C"]]}
    data["weights"]["intake_order_break"] = 7
    for item in data["students"].values():
        item["department"] = "Arts"
    src.write_text(json.dumps(data))
    rows = [{"year": 2035, "placements": {"c": "B"}},
            {"year": 2036, "placements": {"a": "A", "b": "C", "c": "B"}}]
    start.write_text(json.dumps({"case_id": data["case_id"], "years": rows}))
    for count, expected in [(0, 7), (1, 0), (2, 0)]:
        for seed in [11, 19, 37]:
            run([exe, src, start, result, str(seed), "1", work / "stop", "all", "1", str(count)],
                check=True, capture_output=True)
            p = run([checker, src, result], text=True, capture_output=True, check=True)
            actual = int(re.search(r"ok penalty=(\d+)", p.stdout + p.stderr)[1])
            assert actual == expected, (count, seed, actual)
    print("Earlier intake can free the middle room, 7 -> 0")
