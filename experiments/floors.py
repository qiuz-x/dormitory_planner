"""Propose a smaller set of department floors in one building using HiGHS."""
import json
import random
import sys
import collections as C
from pathlib import Path

import highspy as hs

scenario, plan, output, block = sys.argv[1:5]
seed = int(sys.argv[5]) if len(sys.argv)>5 else 1
rng = random.Random(seed)
s = json.loads(Path(scenario).read_bytes())
p = json.loads(Path(plan).read_bytes())
R = s['rooms']
S = s['students']
yrs = s['years']
P = [y['placements'] for y in p['years']]
A = s['resident_survey']
F = {r: (b, k) for b, v in s['buildings'].items() for k, ff in v['floors'].items() for suite in ff for r in suite}
B = [{r: y['beds'].get(r, s['room_capacity'].get(r, 4)) for r in R} for y in yrs]
D = []
d = {i: x['department'] for i, x in S.items()}
for y in yrs:
    d.update(y['transfers'])
    D.append(dict(d))

def collect(z):
    g = C.defaultdict(list)
    for i, r in z.items():
        g[r].append(i)
    return g
N = len(P)
locked = [set(y['fixed']) | {i for g in y['roommate_groups'] for i in g} for y in yrs]
G = [collect(q) for q in P]
stays = []
fixed = [C.Counter() for q in P]
# An interval must fit one physical room for all of its years.
for t, q in enumerate(P):
    for i, r in q.items():
        if R[r] != block or (t and P[t - 1].get(i) == r):
            continue
        u = t
        while u + 1 < N and P[u + 1].get(i) == r:
            u += 1
        anchor = s['previous'].get(i) == r and t == 0 or any((i in locked[k] for k in range(t, u + 1)))
        legal = not anchor and i not in s['needs_step_free'] and all((D[k][i] == D[t][i] for k in range(t, u + 1)))
        st = (i, r, t, u, legal)
        stays.append(st)
        for k in range(t, u + 1):
            if not legal:
                fixed[k][r] += 1
closed = [set() for _ in yrs]
for t, y in enumerate(yrs):
    for job in s['repair_windows']:
        if job['first_year'] <= y['year'] <= job['last_year']:
            if not any(G[t][r] for r in job['rooms']):
                closed[t].update(job['rooms'])
pinned = {(i, t) for i, r, a, z, m in stays if not m for t in range(a, z + 1)}

def floor_model(b, price):
    h = hs.Highs()
    for name, value in [('output_flag', False), ('threads', 1), ('random_seed', seed), ('time_limit', 18.0), ('mip_rel_gap', 0.0)]:
        h.setOptionValue(name, value)
    rr = [r for r in R if R[r] == b]
    fs = sorted({F[r] for r in rr})
    cap = {(f, t): sum((B[t][r] - fixed[t][r] for r in rr if F[r] == f and r not in closed[t])) for f in fs for t in range(N)}
    cs = C.Counter(((F[r], a, z, D[a][i]) for i, r, a, z, m in stays if m))
    held = {(t, F[r], D[t][i]) for i, r, a, z, m in stays if not m for t in range(a, z + 1)}
    old = {(t, F[r], D[t][i]) for t, q in enumerate(P) for i, r in q.items() if R[r] == b}
    demand = C.Counter(((a, z, D[a][i]) for i, r, a, z, m in stays if m))

    def var(u, fee):
        return h.addVariable(ub=u, obj=fee, type=hs.HighsVarType.kInteger)
    free = {r: tuple((B[t][r] - fixed[t][r] if r not in closed[t] else 0 for t in range(N))) for r in rr}
    area = C.defaultdict(list)
    y = C.defaultdict(list)
    ranges = [(a, z) for a in range(N) for z in range(a, N)]
    bound = {(f, a, z): sum((min(free[r][a:z + 1]) for r in rr if F[r] == f)) for f in fs for a, z in ranges}
    activated = {}
    moved = []
    terms = C.defaultdict(list)
    for (a, z, d), n in demand.items():
        assigned = []
        for f in fs:
            upper = min(n, bound[f, a, z])
            if not upper:
                continue
            for m, p in [(cs[f, a, z, d], 0), (upper - cs[f, a, z, d], price * rng.uniform(0.82, 1.18))]:
                if m <= 0:
                    continue
                j = var(m, p)
                if p:
                    moved.append(j)
                y[f, a, z, d].append(j)
                area[f, a, z].append(j)
                assigned.append(j)
                for t in range(a, z + 1):
                    terms[t, f, d].append(j)
            if n >= 10 and y[f, a, z, d]:
                active = var(1, section if cs[f, a, z, d] == 0 else section * 0.4)
                h.addConstr(h.qsum(y[f, a, z, d]) <= upper * active)
        h.addConstr(h.qsum(assigned) == n)
    # Bound stays that overlap an entire interval, including any longer stays.
    for (f, a, z), cap_k in bound.items():
        xs = [q for (g, u, v), items in area.items() if g == f and u <= a and (v >= z) for q in items]
        if xs:
            h.addConstr(h.qsum(xs) <= cap_k)
    # Compress rooms with the same availability. Each class
    # must fit its incoming intervals before we choose particular rooms.
    classes = C.Counter(((F[r], free[r]) for r in rr))
    for f in fs:
        accepted = C.defaultdict(list)
        for (g, profile), mult in classes.items():
            if g != f:
                continue
            occupied = C.defaultdict(list)
            for key in area:
                if key[0] != f:
                    continue
                a, z = key[1:]
                count = mult * min(profile[a:z + 1])
                if not count:
                    continue
                x = var(count, 0)
                accepted[key].append(x)
                for t in range(a, z + 1):
                    occupied[t].append(x)
            for t, xs in occupied.items():
                h.addConstr(h.qsum(xs) <= profile[t] * mult)
        for key in area:
            if key[0] == f:
                h.addConstr(h.qsum(accepted[key]) == h.qsum(area[key]))
    for k, v in terms.items():
        if k in held:
            continue
        t, f, d = k
        activated[k] = var(1, s['weights']['extra_department_floor'] + (0 if k in old else novel))
        h.addConstr(h.qsum(v) <= min(cap[f, t], sum((n for (a, z, g), n in demand.items() if a <= t <= z and d == g))) * activated[k])
        h.addConstr(h.qsum(v) >= activated[k])
    # Require a net saving, even if moving the cohort opens another floor.
    h.addConstr(h.qsum(activated.values()) <= len(old - held) - 1)
    if directed:
        load = C.Counter(((t, F[r], D[t][i]) for t, q in enumerate(P) for i, r in q.items() if R[r] == b))
        targets = [k for k in sorted(old - held) if k in activated]
        if not targets:
            return
        best = min(rng.sample(targets, min(len(targets), rng.randint(2, 6))), key=load.get)
        h.addConstr(activated[best] == 0)
        print('target', best, 'n', load[best], flush=True)
    # Reserve options on floors where anchored residents already have a
    # roommate in another department. Losing all of them is expensive.
    for t in range(N):
        for f in fs:
            here = [(i, r) for r in rr if F[r] == f for i in G[t][r]]
            fixed_need = C.Counter(
                D[t][i] for i, r in here if (i, t) in pinned
                and A.get(i, {}).get('academic_company') == 'different_department'
                and any(D[t][i] != D[t][j] for j in G[t][r])
            )
            for d, n in fixed_need.items():
                if any((a == t and g == f and (e != d) for a, g, e in held)):
                    continue
                present = [u for (a, g, e), u in activated.items() if a == t and g == f and (e != d)]
                missing = h.addVariable(ub=1, obj=7 * n)
                h.addConstr(h.qsum(present) + missing >= 1)
    # Enough places on mixed floors for each cohort wanting other departments.
    eligible = C.Counter(((a, z, D[a][i]) for i, r, a, z, m in stays if m and (A.get(i, {}).get('academic_company') == 'different_department')))
    anchored = C.Counter(((t, F[r], D[t][i]) for i, r, a, z, m in stays if not m for t in range(a, z + 1)))
    others = C.defaultdict(list)
    for (a, z, d), n in eligible.items():
        choices = []
        for f in fs:
            if not y[f, a, z, d]:
                continue
            j = var(n, 0)
            choices.append(j)
            h.addConstr(j <= h.qsum(y[f, a, z, d]))
            for k in range(a, z + 1):
                others[k, f, d].append(j)
        h.addConstr(h.qsum(choices) >= n)
    for (t, f, d), v in others.items():
        other = [j for (k, q, e), xs in terms.items() if k == t and f == q and (d != e) for j in xs]
        n = sum((q for (k, g, e), q in anchored.items() if k == t and f == g and (d != e)))
        h.addConstr(h.qsum(v) <= 3 * (n + h.qsum(other)))
        # A concentration of compulsory cross-department placements tends
        # to fragment intake chains in that department.
        slack = h.addVariable(obj=0.65)
        h.addConstr(h.qsum(v) <= ratio * h.qsum(terms[t, f, d]) + slack)
    h.run()
    if not h.getSolution().value_valid:
        print(b, 'no incumbent', flush=True)
        return
    vals = h.getSolution().col_value

    def total(v):
        return round(sum((vals[j.index] for j in v)))
    saved = len(old) - len(held) - total(activated.values())
    if saved <= 0:
        return
    if total(moved) > max(60, 58 * saved):
        return
    # Given the floor quotas, match labels to physical rooms. Prefer retaining
    # existing roommates, then preserving their occupancy intervals.
    new = C.Counter()
    oldlabel = C.Counter(((r, a, z, D[a][i]) for i, r, a, z, m in stays if m))
    oldroom = C.Counter(((r, a, z) for i, r, a, z, m in stays if m))
    peer = {i for pair in s['peer_links'] for i in pair}
    offer = C.Counter(((r, a, z, D[a][i]) for i, r, a, z, m in stays if m and (i in peer or any((yrs[k]['offered'].get(i) == r for k in range(a, z + 1))))))
    for f in fs:
        sub = hs.Highs()
        for key, val in [('output_flag', False), ('threads', 1), ('time_limit', 2.0)]:
            sub.setOptionValue(key, val)
        used = C.defaultdict(list)
        names = C.defaultdict(list)
        rooms = [r for r in rr if F[r] == f]
        for (g, a, z, d), xs in y.items():
            if f != g or not total(xs):
                continue
            n = total(xs)
            assign = []
            for r in rooms:
                m = min(n, min(free[r][a:z + 1]))
                if not m:
                    continue
                k = (r, a, z, d)
                p = min(offer[k], m)
                q = min(oldlabel[k], m)
                for amount, cost in [(p, -4), (q - p, 0), (m - q, 1 if oldroom[r, a, z] else 1.25)]:
                    if not amount:
                        continue
                    j = sub.addVariable(ub=amount, obj=cost, type=hs.HighsVarType.kInteger)
                    names[k].append(j)
                    assign.append(j)
                    for t in range(a, z + 1):
                        used[r, t].append(j)
            sub.addConstr(sub.qsum(assign) == n)
        for (r, t), v in used.items():
            if not G[t][r] and B[t][r] >= 3:
                active = sub.addVariable(ub=1, obj=0.22, type=hs.HighsVarType.kInteger)
                sub.addConstr(sub.qsum(v) <= free[r][t] * active)
            else:
                sub.addConstr(sub.qsum(v) <= free[r][t])
        if not names:
            continue
        sub.run()
        if not sub.getSolution().value_valid:
            print(b, saved, 'unmatched', f, flush=True)
            return
        sv = sub.getSolution().col_value
        for k, xs in names.items():
            new[k] += round(sum((sv[j.index] for j in xs)))
    new.subtract(oldlabel)
    diff = [[r, a, z, d, q] for (r, a, z, d), q in new.items() if q]
    print(b, saved, 'floors', total(moved), 'shift', sum((q for r, a, z, d, q in diff if q > 0)), 'edits', flush=True)
    return diff

# Break ties differently across runs while keeping actual scoring in C++.
directed = rng.random() < 0.6
section = rng.uniform(2, 8)
novel = rng.uniform(0, 9)
ratio = rng.uniform(0.14, 0.25)
proposal = floor_model(block, rng.uniform(0.6, 4))
Path(output).write_text(json.dumps([proposal] if proposal else []), encoding='utf8')
