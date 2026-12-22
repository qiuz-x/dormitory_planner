"""Two-year regression cases for gather. Run with test_gather.py gather.exe check.exe."""
import json
from pathlib import Path
import re
from subprocess import run
import sys
from tempfile import TemporaryDirectory

from test_bed_cycles import instance


def campus(name):
    # Former roommates a and b leave P. New student c already occupies R.
    rooms = {"P": 3, "L": 2, "R": 3}
    first = dict(a="P", b="P")
    last = dict(a="L", b="L", c="R")
    if name == "relay":
        # R has only one vacancy until x joins the other department's y in U.
        rooms["U"] = 2
        first["x"] = "P"
        last.update(x="R", y="U")
    if name == "no-space":
        rooms["R"] = 2
    residents = {i: (2031 if i in first else 2032, 2033) for i in last}
    data = instance(name, rooms, residents, [2031, 2032], {}, {2031: {}, 2032: {}},
                    {"a": {"keep_roommate": True}, "b": {"keep_roommate": True}})
    for i, person in data["students"].items():
        person["department"] = "D" if i in "abc" else "E"
    data["buildings"]["X"]["floors"] = {str(k): [[r]] for k, r in enumerate(rooms, 1)}
    data["max_moves_per_resident"] = 1
    data["weights"].update(extra_department_floor=35, lost_roommate=14)
    year = data["years"][-1]
    year["move_budget"] = len(first)
    if name != "still-open":
        year["beds"] = {"P": 0}
    if name == "fixed":
        year["fixed"] = {"a": "L"}
    if name == "step-free":
        data.update(needs_step_free=["a"], step_free_rooms=["P", "L"])
    if name=="expensive":
        data["years"][1]["offered"]={"a":"L","b":"L"}
        data["weights"]["changed_offer"]=30
    plan = dict(case_id=name, years=[dict(year=2031, placements=first),
                                     dict(year=2032, placements=last)])
    return data, plan


def check_gather(exe, checker, work):
    source, start, stop = [work / n for n in ("case.json", "start.json", "stop")]

    def score(path):
        result = run([checker, source, path], capture_output=True, text=True)
        log = result.stdout + result.stderr
        match = re.search(r"ok penalty=(\d+)", log)
        assert result.returncode == 0 and match, log
        return int(match[1])

    for name, saving in [("pair", 35), ("relay", 70), ("fixed", 0),
                         ("step-free", 0), ("no-space", 0), ("still-open", 0),
                         ("expensive", 0)]:
        data, plan = campus(name)
        source.write_text(json.dumps(data))
        start.write_text(json.dumps(plan))
        before = score(start)
        for seed in [7, 23, 61]:
            output = work / f"{name}-{seed}.json"
            run([exe, source, start, output, str(seed), "2000", stop], check=True)
            after = score(output)
            assert before - after == saving, (name, seed, before, after)
            actual = json.loads(output.read_bytes())
            assert actual["years"][0] == plan["years"][0]
            if saving:
                last = actual["years"][1]["placements"]
                assert last["a"] == last["b"] == last["c"] == "R"
                if name == "relay":
                    assert last["x"] == last["y"] == "U"
            else:
                assert actual == plan, (name, seed)
        print(name, before, "->", after)


if __name__ == "__main__":
    with TemporaryDirectory() as tmp:
        check_gather(sys.argv[1], sys.argv[2], Path(tmp))
