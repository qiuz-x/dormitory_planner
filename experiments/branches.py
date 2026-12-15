"""Run two independent C++ searches and check each improvement before publishing."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from tempfile import TemporaryDirectory
import argparse
import os
import re
import shutil
import subprocess

bin_dir = Path(__file__).resolve().parents[1] / "build"


def score(scenario, path):
    result = subprocess.run([bin_dir/"check_plan.exe", scenario, path], check=True,
                            text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return int(re.search(r"ok penalty=(\d+)", result.stdout)[1])


def search(args, work):
    best = score(args.input, args.start)
    leader = work / "best.json"
    shutil.copyfile(args.start, leader)
    lines = [work/"a.json", work/"b.json"]
    for line in lines:
        shutil.copyfile(leader, line)

    def advance(index):
        line = lines[index]
        candidate = line.with_suffix(".new")
        seed = args.seed + 2 * step + index
        subprocess.run([bin_dir/"planner.exe", args.input, candidate,
                        str(seed), line, "1"], check=True)
        # Keep ties in this branch, then take independent gains from the leader.
        subprocess.run([bin_dir/"merge.exe", args.input, candidate, line, leader],
                       check=True)

    with ThreadPoolExecutor(max_workers=2) as pool:
        for step in range(args.rounds):
            list(pool.map(advance, range(len(lines))))
            merged = work / "merged.json"
            subprocess.run([bin_dir/"merge.exe", args.input, leader, merged, *lines],
                           check=True)
            penalty = score(args.input, merged)
            print("round", step + 1, "best", best, "candidate", penalty, flush=True)
            if penalty < best:
                best = penalty
                os.replace(merged, leader)
                os.replace(shutil.copyfile(leader, work/"checked.json"), args.output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("input", "start", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--rounds", type=int, default=1)
    args = parser.parse_args()
    if args.output.exists():
        parser.error("Use a new output path to keep existing results intact")
    with TemporaryDirectory(dir=args.output.parent) as directory:
        search(args, Path(directory))
