"""Compile and test in a temporary directory. Optional argument: course data root."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

from audit import violations
from test_gather import check_gather
from test_reschedule import check_reschedule
from test_intake_rows import check_rows
from test_intake_floor import check_intake_floor
from test_floor_zone import check_floor_zone
from test_floor_swap import check_floor_swap
from test_closure import check_closure
from test_bed_cycles import check_cycles, check_linked_cycles, check_panels
from test_merge import check_merge
from test_halls import check_halls
from test_groups import check_groups
from test_queues import check_guided, check_queues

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
    if not data and not full:
        return

    checker = build("course-tools/tools/check_plan.cpp")
    cycles = build("experiments/bed_cycles.cpp")
    check_cycles(cycles, checker, work, build("experiments/inbound.cpp"))
    check_linked_cycles(build("experiments/linked_cycles.cpp"), checker, work)
    check_gather(build("experiments/gather.cpp"), checker, work)
    check_reschedule(build("experiments/reschedule.cpp"), checker, work)
    check_rows(build("experiments/intake_rows.cpp"), checker, work)
    check_intake_floor(build("experiments/intake_floor.cpp"), checker, work)
    check_floor_zone(build("experiments/floor_zone.cpp"), checker, work)
    check_floor_swap(build("experiments/floor_swap.cpp"), checker, work)
    check_closure(build("experiments/closure.cpp"), checker, work)
    check_halls(build("experiments/parallel_halls.cpp"), checker, work)
    check_panels(build("problem_168/panel.cpp"), checker, work)
    check_groups(build("experiments/evacuate.cpp"), build("experiments/reunion.cpp"),
                 checker, work, build("tests/test_roster.cpp"), cycles)
    check_queues(build("experiments/queues.cpp"), checker, work)
    check_guided(build("experiments/guided.cpp"), checker, work)
    planner = build("planner.cpp")
    merge = build("problem_168/merge.cpp")
    check_merge(merge, checker, work)
    bound = build("tests/open_move_bound.cpp")
    if full:
        build("experiments/repack.cpp")
    if not data:
        return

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
        # Compare against the saved result without overwriting it.
        snapshot = work / "answer.json"
        candidates = work / "choices.json"
        snapshot.write_bytes(answer.read_bytes())
        candidates.write_bytes(choices.read_bytes())
        replay = work / "replay.json"
        run(merge, scenario, candidates, replay)
        assert replay.read_bytes() == snapshot.read_bytes()
        assert score(scenario, replay) <= 121821  # published course result
        print("Exact replay", hashlib.sha256(replay.read_bytes()).hexdigest())
        run(bound, scenario, snapshot, "room")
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
    parser.add_argument("--full", action="store_true",
                        help="run the synthetic suite and, with course data, optimization and practice checks")
    args = parser.parse_args()
    (ROOT/"build").mkdir(exist_ok=True)
    with TemporaryDirectory(dir=ROOT/"build") as folder:
        test(Path(folder), args.data, args.full)
    print("All requested checks passed.")
