"""Compile and test in a temporary directory. Optional argument: course data root."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

from audit import violations

ROOT = Path(__file__).resolve().parents[1]


def run(*args):
    result = subprocess.run(args, text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT)
    print(result.stdout.strip(), flush=True)
    result.check_returncode()
    return result.stdout


def test(work, data, full):
    def build(source):
        binary = work / (Path(source).stem + ".exe")
        subprocess.run(["g++", "-std=c++11", "-O2", ROOT/source, "-o", binary], check=True)
        return binary

    run(build("tests/test_matching.cpp"))
    model = {"warm": [2, 3], "rows": [[0, 2, [[0, 1]]], [1, 2, [[1, 1]]]]}
    assert list(violations(model)) == [(1, 3, 1, 2)]
    if not data:
        return

    checker = build("course-tools/tools/check_plan.cpp")
    planner = build("planner.cpp")
    merge = build("problem_168/merge.cpp")
    bound = build("tests/open_move_bound.cpp")

    def score(scenario, answer):
        report = run(checker, scenario, answer)
        return int(re.search(r"ok penalty=(\d+)", report)[1])

    for n in range(163, 169):
        scenario = data / f"problem_{n}/input.json"
        initial = work / f"{n}.json"
        run(planner, scenario, initial, "0", "-", "0")
        print(n, flush=True)
        base = score(scenario, initial)

    source = data / "problem_168"
    scenario = source / "input.json"
    answer = source / "output1.json"
    choices = source / "choices.json"
    if choices.exists():
        replay = work / "replay.json"
        run(merge, scenario, choices, replay)
        assert score(scenario, replay) == 124996
        assert replay.read_bytes() == answer.read_bytes()
        print("Exact replay", hashlib.sha256(replay.read_bytes()).hexdigest())
        run(bound, scenario, answer, "room")
    if full:
        after = work / "after.json"
        run(planner, scenario, after, "17", initial, "1")
        improved = score(scenario, after)
        assert improved <= base
        merged = work / "merged.json"
        run(merge, scenario, after, merged, initial)
        assert score(scenario, merged) <= improved
        practice = work / "practice.json"
        run(sys.executable, ROOT/"course-tools/tools/practice.py", scenario,
            practice, "--seed", "42")
        run(planner, practice, after, "0", "-", "0")
        score(practice, after)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data", type=Path, nargs="?")
    parser.add_argument("--full", action="store_true")
    args = parser.parse_args()
    (ROOT/"build").mkdir(exist_ok=True)
    with TemporaryDirectory(dir=ROOT/"build") as folder:
        test(Path(folder), args.data, args.full)
    print("All requested checks passed.")
