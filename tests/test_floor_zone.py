"""Two full floors exchange residents for the entire duration of their stay."""
import json
import re
from subprocess import run

from test_bed_cycles import instance


def check_floor_zone(exe, checker, work):
    src, start, out = (work / f for f in ("zone.json", "before.json", "after.json"))
    terms = [2031, 2032]
    old = dict(a="A", b="C", c="B", d="D")
    for mode in ("full", "new", "notice", "access", "fixed"):
        beds = dict.fromkeys("ABCD", 1)
        offers = {t: {} for t in terms}
        if mode == "notice":
            offers[2031]["b"] = "C"
        data = instance(mode, beds, dict.fromkeys("abcd", (2031, 2033)), terms, {}, offers, {})
        data["buildings"]["X"]["floors"] = {"1": [["A", "B"]], "2": [["C", "D"]]}
        for i in "abcd":
            data["students"][i]["department"] = "Art" if i in "ab" else "Math"
        if mode == "fixed":
            data["years"][1]["fixed"] = {"b": "C"}
        if mode == "access":
            data.update(needs_step_free=["b"], step_free_rooms=["C"])
        src.write_text(json.dumps(data))
        initial = dict(a="C", b="D", c="A", d="B") if mode == "new" else old
        plan = dict(case_id=mode, years=[dict(year=t, placements=initial) for t in terms])
        start.write_text(json.dumps(plan))
        for seed in (9, 67):
            run([exe, src, start, out, str(seed), "4000", work / "stop", "2031",
                 "X", "1.7", "2", "Art=1", "Math=2"], check=True, capture_output=True)
            report = run([checker, src, out], check=True, capture_output=True, text=True)
            rows = [y["placements"] for y in json.loads(out.read_bytes())["years"]]
            assert rows[0] == rows[1]
            if mode in ("full", "new"):
                assert {rows[0][i] for i in "ab"} == set("AB")
                assert {rows[0][i] for i in "cd"} == set("CD")
                assert re.search(r"ok penalty=0\b", report.stdout + report.stderr)
            else:
                assert rows[0] == old
    print("Two-floor exchanges, restrictions and continuous stays passed")
