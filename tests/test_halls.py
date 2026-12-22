"""Optimal solutions for an exchange covering two parallel corridors."""
import json
from itertools import product
import re
from subprocess import run

from test_bed_cycles import instance, mixed_campus


def check_halls(exe, checker, work):
    src, start, result = [work/name for name in ("input.json", "start.json", "result.json")]

    def score(p):
        run_check = run([checker, src, p], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", run_check.stdout + run_check.stderr)[1])

    def solve(seed, rounds):
        run([exe, src, start, result, str(seed), "9", "32", str(rounds)],
            capture_output=True, text=True, check=True)
        return score(result)

    for n in (3, 5, 7):
        year = 2032
        top = [f"a{k}" for k in range(n + 2)]
        bottom = [f"b{k}" for k in range(n + 2)]
        rooms = top + bottom
        people = {i: (year, year + 1) for i in rooms}
        previous = {f"old{i}": i for i in rooms}
        survey, offered = {}, {}
        for i in rooms:
            k = int(i[1:])
            people["old" + i] = (year - 1, year + 1)
            survey[i] = survey["old" + i] = dict(sleep_hour=19 + k, bedtime_tolerance=0)
            opposite = bottom if i[0] == "a" else top
            offered[i] = i if k in (0, n + 1) else opposite[k]
        s = instance("parallel-" + str(n), dict.fromkeys(rooms, 2), people, [year],
                     previous, {year: offered}, survey)
        for i in rooms:
            s["students"][i]["department"] = i[0]
        ends = {i: i for i in rooms if int(i[1:]) in (0, n + 1)}
        s["years"][0]["fixed"] = {**previous, **ends}
        s["buildings"]["X"]["floors"] = {"1": [[i] for i in top], "2": [[i] for i in bottom]}
        s["weights"].update(bedtime_mismatch=100, changed_offer=1, intake_order_break=7)
        src.write_text(json.dumps(s))
        row = dict(year=year, placements={**previous, **offered})
        start.write_text(json.dumps(dict(case_id=s["case_id"], years=[row])))

        # Changing column costs at least 100. Within a column, keep both
        # offers or swap them. Each boundary cuts both intake sequences.
        costs = []
        for bits in product((0, 1), repeat=n):
            flags = (1,) + bits + (1,)
            cuts = sum(i != j for i, j in zip(flags, flags[1:]))
            costs.append(2 * sum(bits) + 14 * cuts + 2 * (not all(bits)))
        assert costs[-1] < costs[0] < min(costs[1:-1])
        assert score(start) == costs[0]
        assert all(solve(seed, 4) == min(costs) for seed in (7, 23, 61))
        print("Paired corridors", n, costs[0], "->", min(costs))

    for seed in (1297, 1379, 1901, 2953):
        data, plan = mixed_campus(seed)
        src.write_text(json.dumps(data))
        start.write_text(json.dumps(plan))
        assert solve(seed, 2) <= score(start)
