"""Small instances with a known optimum for the bed-cycle search."""
from collections import Counter
from itertools import combinations, permutations
import random
import json
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
import re
import sys


def instance(name, rooms, residents, years, previous, offers, surveys):
    names = ('move repeated_move reserve_shortfall temporary_block_year outside_preferred '
             'unmet_request changed_offer deferred_repair move_from_open_room '
             'extra_department_floor move_overload standby_shortfall ready_room_shortfall '
             'intake_order_break peer_distance bedtime_mismatch dark_conflict quiet_conflict '
             'study_conflict academic_mismatch lost_roommate repeat_dissatisfaction')
    weights = dict.fromkeys(names.split(), 1)
    weights.update(changed_offer=8, dark_conflict=30, quiet_conflict=30, study_conflict=30)
    students = {i: dict(gender="F", department=i, first_year=a, end_year=b)
                for i, (a, b) in residents.items()}
    terms = []
    for year in years:
        terms.append(dict(year=year, beds={}, fixed=previous, transfers={}, move_budget=0,
                          reserve={"X": 0}, minimum_vacancy={"X": 0}, standby_beds={"X": 0},
                          ready_room_target={"X": 0}, pinned_blocks={}, preferred_blocks={},
                          roommate_groups=[], building_requests={}, offered=offers[year]))
    return dict(case_id=name, students=students, room_capacity=rooms, previous=previous,
                rooms=dict.fromkeys(rooms, "X"), weights=weights, years=terms, peer_links=[],
                buildings={"X": dict(gender="F", temporary=False, floors={"1": [list(rooms)]})},
                max_moves_per_resident=0, max_department_buildings=1, repair_windows=[],
                resident_survey=surveys, survey_priority_multiplier=2)


def check_cycles(exe, checker, work, inbound=None):
    scenario, start, result = (work / s for s in ["small.json", "start.json", "result.json"])

    def score(path):
        proc = run([checker, scenario, path], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", proc.stderr + proc.stdout)[1])

    def evaluate(data, initial, swaps=(), linked=False, optimum=0):
        scenario.write_text(json.dumps(data))
        rows = [dict(year=t["year"], placements=p) for t, p in zip(data["years"], initial)]
        start.write_text(json.dumps(dict(case_id=data["case_id"], years=rows)))
        baseline = score(start)
        assert baseline > 0
        if inbound:
            run([inbound, scenario, start, result, "7", "3", "12"], check=True)
            reverse_score = score(result)
            assert reverse_score <= baseline
            if data["case_id"] in ("consecutive-stays", "three-rooms"):
                assert reverse_score == optimum
        for i, j in combinations(swaps, 2):
            p = dict(rows[0]["placements"])
            p[i], p[j] = p[j], p[i]
            result.write_text(json.dumps(dict(case_id=data["case_id"],
                                             years=[dict(year=rows[0]["year"], placements=p)])))
            assert score(result) > baseline
        seeds = [7, 23] if linked else [7]
        for flags in ([], ["staged"]):
            scores = []
            for seed in seeds:
                run([exe, scenario, start, result, str(seed), "3" if linked else "1", *flags], check=True)
                actual = score(result)
                assert actual < baseline
                scores.append(actual)
            if linked:
                # Multiple paths may be valid local minima. Verify what the
                # combined set of runs can reach, not one path through the graph.
                assert min(scores) <= 23
            else:
                assert scores == [optimum]
            print(data["case_id"], baseline, "->", scores)

    # All beds are occupied. A two-year stay must trade with successive one-year stays.
    terms = instance("consecutive-stays", {"R": 1, "S": 1},
                     {"a": (2031, 2033), "b": (2031, 2032), "c": (2032, 2033)},
                     [2031, 2032], {}, {2031: {"a": "S", "b": "R"}, 2032: {"c": "R"}}, {})
    evaluate(terms, [{"a": "R", "b": "S"}, {"a": "R", "c": "S"}])

    # A department can leave its last room on one floor and open another at no net cost.
    crossing = instance("new-floor", {"R": 1, "S": 1}, {"a": (2033, 2034), "b": (2033, 2034)},
                        [2033], {}, {2033: {"a": "S", "b": "R"}}, {})
    crossing["buildings"]["X"]["floors"] = {"1": [["R"]], "2": [["S"]]}
    crossing["weights"]["extra_department_floor"] = 30
    evaluate(crossing, [{"a": "R", "b": "S"}])

    # Returning x to A saves 62. The only replacement in B costs 30,
    # which is more than the usual search threshold for one transition.
    home = instance("return-home", {"A": 1, "B": 2},
                    {"x": (2030, 2032), "y": (2031, 2032), "z": (2030, 2032)},
                    [2031], {"x": "A", "z": "B"}, {2031: {}},
                    {"y": {"quiet": True}, "z": {"night_noise": True}})
    home["years"][0]["fixed"] = {"z": "B"}
    home["weights"]["move_from_open_room"] = 60
    home["max_moves_per_resident"] = 1
    evaluate(home, [{"x": "B", "y": "A", "z": "B"}], optimum=30)

    # A and B have three beds. Moving the only resident of A into B
    # exchanges the spare room. A repair may use any year in its window.
    for kind in ["spare", "alternate", "free-up"]:
        free = kind == "free-up"
        residents = {"a": (2031, 2032), "p": (2030, 2033)}
        if free:
            residents["b"] = (2032, 2033)
        sample = instance(kind, {"A": 3, "B": 3, "C": 1}, residents, [2031, 2032],
                          {"p": "C"}, {2031: {"a": "A" if free else "B"}, 2032: {}}, {})
        sample["students"]["a"]["department"] = "p"
        sample["weights"].update(changed_offer=12, ready_room_shortfall=16, deferred_repair=240)
        if kind == "spare":
            sample["years"][0]["ready_room_target"]["X"] = 1
        else:
            sample["repair_windows"] = [dict(id="work", rooms=["A" if free else "B"],
                                              first_year=2031, last_year=2032)]
        final = {"p": "C"}
        if free:
            final["b"] = "A"
            sample["years"][1]["fixed"] = final
        evaluate(sample, [{"a": "A", "p": "C"}, final], optimum=12 if free else 0)

    # Every two-person swap violates a preference. A three-room rotation costs zero.
    pins = {"p": "R", "q": "S", "r": "T"}
    residents = {k: (2039, 2041) for k in pins}
    residents.update({k: (2040, 2041) for k in "abc"})
    rotation = instance("three-rooms", {"R": 2, "S": 2, "T": 2}, residents, [2040], pins,
                        {2040: {"a": "S", "b": "T", "c": "R"}},
                        {"a": {"dark": True, "sleep_hour": 22}, "b": {"quiet": True},
                         "c": {"private_study": True}, "p": {"night_noise": True},
                         "q": {"hosts_study": True}, "r": {"sleep_hour": 24, "late_activity": "light"}})
    evaluate(rotation, [dict(pins, a="R", b="S", c="T")], "abc")

    # Both endpoints of an order link or a peer link may move in the same cycle.
    linked = instance("linked", dict.fromkeys("ABCDEF", 1), {i: (2031, 2032) for i in "abcdef"},
                      [2031], {}, {2031: {}}, {})
    for student in linked["students"].values():
        student["department"] = "D"
    linked["weights"].update(intake_order_break=7, peer_distance=3)
    linked["peer_links"] = [["a", "d"], ["c", "f"], ["d", "e"]]
    linked["buildings"]["X"]["floors"] = {"1": [["A", "B"], ["C"]], "2": [["D"], ["E", "F"]]}
    evaluate(linked, [dict(zip("abcdef", "ADBECF"))], linked=True)


def check_linked_cycles(exe, checker, work):
    """Use the checker to establish small optima for linked exchanges."""
    source, start, result = [work / name for name in ["case.json", "before.json", "after.json"]]

    def score(plan):
        proc = run([checker, source, plan], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", proc.stdout + proc.stderr)[1])

    for name, layout in [("intake-chain", "CDAB"), ("new-suite", "ABCD")]:
        offers = {} if name == "intake-chain" else {"a": "A", "b": "B"}
        data = instance(name, dict.fromkeys("ABCD", 1), dict.fromkeys("abcd", (2031, 2032)),
                        [2031], {}, {2031: offers}, {})
        data["weights"].update(changed_offer=2, peer_distance=3, intake_order_break=7)
        if name == "intake-chain":
            for student in data["students"].values():
                student["department"] = "D"
        else:
            data["peer_links"] = [["a", "b"]]
            data["buildings"]["X"]["floors"] = {"1": [["A"]], "2": [["B"]], "3": [["C", "D"]]}
        source.write_text(json.dumps(data))

        def write(rooms):
            row = dict(year=2031, placements=dict(zip("abcd", rooms)))
            start.write_text(json.dumps(dict(case_id=name, years=[row])))

        costs = {}
        for rooms in permutations(layout):
            write(rooms)
            costs[rooms] = score(start)
        write(layout)
        baseline = costs[tuple(layout)]
        single = min(v for p, v in costs.items() if sum(a != b for a, b in zip(p, layout)) == 2)
        optimum = min(costs.values())
        assert single >= baseline > optimum
        if name == "intake-chain":
            assert single > baseline
        for seed in [7, 23, 61]:
            run([exe, source, start, result, str(seed), "4", "12"], check=True)
            assert score(result) == optimum
        print(name, baseline, "->", optimum, "best single exchange", single)

    # A full chain of disjoint swaps is necessary. Each free resident
    # can use one of two rooms without a 100-point bedtime conflict.
    for n in [3, 4, 5]:
        rooms = "ABCDEFGHIJ"[:2*n]
        people = "abcdefghij"[:2*n]
        fixed = dict(zip("qrstuvwxyz", rooms))
        home = dict(zip(people, rooms))
        residents = dict.fromkeys(people, (2031, 2032))
        residents.update(dict.fromkeys(fixed, (2030, 2032)))
        surveys = {i: dict(sleep_hour=21+rooms.index(r)//2, bedtime_tolerance=0)
                   for i, r in {**fixed, **home}.items()}
        data = instance(f"linked-{n}", dict.fromkeys(rooms, 2), residents, [2031],
                        fixed, {2031: home}, surveys)
        data["peer_links"] = [[people[k], people[k+3]] for k in range(0, 2*n-2, 2)]
        suites = [rooms[:1]] + [rooms[k:k+2] for k in range(1, 2*n-1, 2)] + [rooms[-1:]]
        data["buildings"]["X"]["floors"] = {str(k+1): [list(pair)] for k, pair in enumerate(suites)}
        data["weights"].update(peer_distance=2*n-1, changed_offer=2*n-3, bedtime_mismatch=100)
        source.write_text(json.dumps(data))
        scores = []
        for mask in range(1 << n):
            places = dict(fixed)
            for k, i in enumerate(people):
                swap = mask & (1 << (k//2))
                places[i] = rooms[k ^ 1] if swap else rooms[k]
            row = dict(year=2031, placements=places)
            start.write_text(json.dumps(dict(case_id=data["case_id"], years=[row])))
            if not mask:
                initial = start.read_bytes()
            scores.append(score(start))
        assert scores[-1] < scores[0] < min(scores[1:-1]) and scores[0] < 100
        start.write_bytes(initial)
        for seed in [7, 23, 61]:
            run([exe, source, start, result, str(seed), "4", "10"], check=True)
            assert score(result) == scores[-1]
        print(data["case_id"], scores[0], "->", scores[-1])


def mixed_campus(seed):
    """Generate four cohorts with different stay lengths and fixed roommates."""
    rng = random.Random(seed)
    years = list(range(2035, 2039))
    rooms = [f"{f}-{r:02d}" for f in [1, 2, 3] for r in range(10)]
    capacity = {r: rng.choice([3, 4, 4]) for r in rooms}
    periods, home, survey, departments = {}, {}, {}, {}
    offers = {year: {} for year in years}
    intake = []
    for year in years:
        people = []
        loads = Counter(home[i] for i, (_, end) in periods.items() if end > year)
        free = [r for r in rooms for _ in range(capacity[r] - loads[r])]
        rng.shuffle(free)
        for n in range(min(37, len(free) - 4)):
            i = str(year * 100 + n)
            people.append(i)
            home[i] = free.pop()
            departments[i] = rng.choice(["M", "E", "P"])
            periods[i] = (year, year + rng.choice([1, 2, 2, 3, 3]))
            survey[i] = dict(sleep_hour=rng.randrange(21, 27), bedtime_tolerance=rng.randint(1, 4),
                             night_noise=rng.random() < .15, quiet=rng.random() < .5,
                             private_study=rng.random() < .4, hosts_study=rng.random() < .25,
                             academic_company=rng.choice(["same_department", "different_department", "either"]))
            if not rng.randrange(7):
                offers[year][i] = rng.choice(rooms)
        intake.append(people)
    data = instance(f"mixed-{seed}", capacity, periods, years, {}, offers, survey)
    for i, dept in departments.items():
        data["students"][i]["department"] = dept
    data["buildings"]["X"]["floors"] = {
        str(f + 1): [rooms[k:k + 2] for k in range(f * 10, f * 10 + 10, 2)] for f in range(3)
    }
    data["weights"].update(quiet_conflict=9, study_conflict=5, peer_distance=3, intake_order_break=7,
                           extra_department_floor=18, bedtime_mismatch=4, academic_mismatch=6,
                           repeat_dissatisfaction=4, move_from_open_room=50)
    for group in intake:
        people = group[:]
        rng.shuffle(people)
        for i in range(0, len(people) - 1, 6):
            data["peer_links"].append(people[i:i + 2])
    rows = []
    for term, group in zip(data["years"], intake):
        year = term["year"]
        active = {i: home[i] for i, (a, b) in periods.items() if a <= year < b}
        term["fixed"] = {group[0]: home[group[0]]}
        matches = [[i for i, room in active.items() if room == r and i != group[0]] for r in rooms]
        term["roommate_groups"] = [next(row[:2] for row in matches if len(row) >= 2)]
        rows.append(dict(year=year, placements=active))
    return data, dict(years=rows, case_id=data["case_id"])


def check_panels(exe, checker, work):
    source, start, result = [work / name for name in ["case.json", "before.json", "after.json"]]

    def score(plan):
        proc = run([checker, source, plan], capture_output=True, text=True, check=True)
        return int(re.search(r"ok penalty=(\d+)", proc.stdout + proc.stderr)[1])

    for seed in [1019, 2027, 3041]:
        data, initial = mixed_campus(seed)
        source.write_text(json.dumps(data))
        start.write_text(json.dumps(initial))
        before = score(start)
        run([exe, source, start, result, str(seed), "26"], check=True)
        after = score(result)
        assert after < before
        print("Panel search", seed, before, "->", after)


if __name__ == "__main__":
    with TemporaryDirectory() as directory:
        check_cycles(sys.argv[1], sys.argv[2], Path(directory))
