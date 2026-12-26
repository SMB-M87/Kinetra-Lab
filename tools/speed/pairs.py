import csv, math, shutil, subprocess, sys
bench, rounds, first, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
exp = "labs/i4sim/experiments/reservations.json"
free = {"elapsed_ms", "ticks_per_second", "replay"}
seen, ratios = {}, {}
log = open(out, "w", buffering=1)
print("round,seed,first,astar_tps,reservations_tps,ratio", file=log)
def run(variant, seed):
    shutil.rmtree("speed-out", ignore_errors=True)
    subprocess.run([bench, "run", exp, "--variant", variant, "--scenario", "8640x4800", "--seed", str(seed),
                    "--jobs", "1", "--output", "speed-out"], check=True, stdout=subprocess.DEVNULL)
    row, = csv.DictReader(open("speed-out/runs.csv"))
    rest = {k: v for k, v in row.items() if k not in free}
    if seen.setdefault((variant, seed), rest) != rest:
        raise SystemExit(f"{variant} seed {seed} differs between rounds")
    return float(row["ticks_per_second"])
for r in range(1, rounds + 1):
    for seed in range(1, 31):
        order = ["astar", "reservations"]
        if (r + seed + first) % 2:
            order.reverse()
        tps = {v: run(v, seed) for v in order}
        q = tps["reservations"] / tps["astar"]
        ratios.setdefault(seed, []).append(q)
        print(r, seed, order[0], tps["astar"], tps["reservations"], f"{q:.5f}", sep=",", file=log)
    means = [sum(v) / len(v) for v in ratios.values()]
    m = sum(means) / 30
    sd = math.sqrt(sum((x - m) ** 2 for x in means) / 29)
    last = [v[-1] for v in ratios.values()]
    print(f"after round {r}: mean {m:.4f}, sd of seeds {sd:.4f}, 95% +- {2.045 * sd / math.sqrt(30):.4f}; this round {sum(last) / 30:.4f}", flush=True)
