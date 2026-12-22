"""Two changes in different years can preserve a roommate only together."""
import json
from pathlib import Path
import re
from subprocess import run
import sys
from tempfile import TemporaryDirectory

from test_bed_cycles import instance


def check_merge(merge, checker, work):
    terms = [2031, 2032]
    data = instance("linked-years", dict.fromkeys("RS", 2), {i: (2031, 2033) for i in "abc"},
                    terms, {}, {2031: {"b": "S"}, 2032: {"a": "V"}},
                    {"a": {"keep_roommate": True}})
    data["weights"]["lost_roommate"] = 20
    data["max_moves_per_resident"] = 1
    data["buildings"]["Y"] = dict(gender="F", temporary=False, floors={"1": [["U", "V"]]})
    data["room_capacity"].update(U=2, V=2)
    data["rooms"].update(U="Y", V="Y")
    for entry in data["years"]:
        for key in ["reserve", "minimum_vacancy", "standby_beds", "ready_room_target"]:
            entry[key]["Y"] = 0
    data["years"][1]["beds"] = {"R": 0, "S": 0}
    scenario = work / "linked-years.json"
    scenario.write_text(json.dumps(data))
    start = [dict(a="R", b="R", c="S"), dict(a="U", b="U", c="V")]
    better = [dict(a="R", b="S", c="R"), dict(a="V", b="U", c="V")]

    def score(path):
        p = run([checker, scenario, path], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", p.stdout + p.stderr)[1])

    candidates, scores = [], []
    for i, rows in enumerate([start, [better[0], start[1]], [start[0], better[1]], better]):
        path = work / f"parent-{i}.json"
        plan = [dict(year=y, placements=row) for y, row in zip(terms, rows)]
        path.write_text(json.dumps(dict(case_id=data["case_id"], years=plan)))
        candidates.append(path)
        scores.append(score(path))
    assert scores[3] < scores[0] < min(scores[1], scores[2])
    for left, right in [(0, 3), (3, 0)]:
        merged = work / "linked-merged.json"
        run([merge, scenario, candidates[left], merged, candidates[right]], check=True)
        assert score(merged) == scores[3]
    print("Linked years", scores[0], "->", scores[3], "both directions")


if __name__ == "__main__":
    with TemporaryDirectory() as directory:
        check_merge(sys.argv[1], sys.argv[2], Path(directory))
