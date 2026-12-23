from __future__ import annotations

import json
import math
from dataclasses import dataclass, field
from pathlib import Path

QUANTITIES = {
    "tribes_alive": "grazer tribes with anybody living at the last observation",
    "grazers": "grazers living at the last observation, all tribes",
    "crafts": "crafts known in any tribe (the ladder's rung reached)",
    "starved": "grazers starved over the run",
    "aged": "grazers dead of age over the run",
    "caught": "grazers caught by hunters over the run",
    "eaten": "food eaten by grazers since the observation began, all tribes",
    "fires": "fires burning at the last observation, all tribes",
    "size": "the living grazers' mean size at the last observation",
    "size_spread": "the largest standard deviation of size within a tribe at the last observation",
    "boldness": "the living grazers' mean boldness at the last observation",
    "curiosity": "the living grazers' mean curiosity at the last observation",
    "sociability": "the living grazers' mean sociability at the last observation",
    "time_constant": "the living grazers' mean time constant of a hidden unit, in decisions",
    "mutation_strength": "the living grazers' mean factor of mutation strength at the last observation",
    "efficiency_grazers": "under --ecology flow: the energy grazers took in over the light plants took",
    "efficiency_hunters": "under --ecology flow: the energy hunters took in over what grazers took in",
    "soil_grazers": "with a ground: its richness under the grazers, percent of ordinary, mean over the tribes' "
                    "observations until each dies out",
    "soil_camps": "with a ground: its richness under the camps, percent of ordinary, mean over the tribes' "
                  "observations with a camp",
    "barren": "with a ground: food that did not grow because the ground was poor, over the run",
    "season_grazers": "with seasons: the season where the tribes live, percent of ordinary, mean over the tribes' "
                      "observations until each dies out",
}
GROUND_MEANS = {"soil_grazers": "grazers", "soil_camps": "camps", "season_grazers": "season"}
LEVEL = 0.95


def read_jsonl(path: Path) -> list[dict]:
    if not path.exists():
        return []
    return [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]


def ground_quantities(rows: list[dict]) -> dict[str, float]:
    values: dict[str, float] = {}
    tribes = [row for row in rows if row["of"] == "tribe"]
    for name, key in GROUND_MEANS.items():
        seen = [row[key] for row in tribes if row.get(key) is not None]
        if seen:
            values[name] = 100.0 * mean(seen)
    refused = [row["barren"] for row in rows if row["of"] == "world"]
    if refused:
        values["barren"] = float(refused[-1])
    return values


def seed_quantities(runs: list[dict], rows: list[dict], flows: list[dict] | None = None,
                    grounds: dict[int, dict[str, float]] | None = None) -> dict[str, list[float]]:
    by_seed = {row["seed"]: row for row in flows or []}
    done = sorted(run["seed"] for run in runs if run["status"] == "done")
    values: dict[str, list[float]] = {name: [] for name in QUANTITIES}
    for seed in done:
        tribes = [row for row in rows if row["seed"] == seed]
        values["tribes_alive"].append(float(sum(1 for row in tribes if row["living"] > 0)))
        values["grazers"].append(float(sum(row["living"] for row in tribes)))
        values["crafts"].append(float(len({craft for row in tribes for craft in row["crafts"]})))
        for cause in ("starved", "aged", "caught"):
            values[cause].append(float(sum(row[cause] for row in tribes)))
        for name in ("eaten", "fires"):
            if any(name in row for row in tribes):
                values[name].append(float(sum(row.get(name, 0) for row in tribes)))
        living = sum(row["living"] for row in tribes if "size" in row)
        for name in ("size", "boldness", "curiosity", "sociability", "time_constant", "mutation_strength"):
            if living > 0:
                values[name].append(sum(row[name] * row["living"] for row in tribes if "size" in row) / living)
        if any("size_spread" in row for row in tribes):
            values["size_spread"].append(float(max(row.get("size_spread", 0) for row in tribes)))
        for name in ("efficiency_grazers", "efficiency_hunters"):
            share = by_seed.get(seed, {}).get(name)
            if share is not None:
                values[name].append(float(share))
        for name, value in (grounds or {}).get(seed, {}).items():
            values[name].append(value)
    return values


def read_observation(directory: Path) -> dict[str, list[float]]:
    runs = read_jsonl(directory / "runs.jsonl")
    grounds = {run["seed"]: ground_quantities(read_jsonl(directory / f"seed-{run['seed']}" / "ground.jsonl"))
               for run in runs if run["status"] == "done"}
    return seed_quantities(runs, read_jsonl(directory / "summary.jsonl"), read_jsonl(directory / "flows.jsonl"),
                           grounds)


def t_two_sided(t: float, df: int) -> float:
    theta = math.atan(t / math.sqrt(df))
    sine, cosine = math.sin(theta), math.cos(theta)
    if df % 2 == 1:
        if df == 1:
            return 2.0 * theta / math.pi
        term = series = cosine
        for j in range(1, (df - 1) // 2):
            term *= cosine * cosine * (2 * j) / (2 * j + 1)
            series += term
        return 2.0 / math.pi * (theta + sine * series)
    term = series = 1.0
    for j in range(1, df // 2):
        term *= cosine * cosine * (2 * j - 1) / (2 * j)
        series += term
    return sine * series


def t_quantile(df: int, level: float = LEVEL) -> float:
    if df < 1:
        raise ValueError("t needs at least one degree of freedom")
    low, high = 0.0, 1.0
    while t_two_sided(high, df) < level:
        high *= 2.0
    for _ in range(200):
        middle = (low + high) / 2.0
        if t_two_sided(middle, df) < level:
            low = middle
        else:
            high = middle
    return (low + high) / 2.0


def mean(values: list[float]) -> float:
    return sum(values) / len(values)


def variance(values: list[float]) -> float:
    centre = mean(values)
    return sum((value - centre) ** 2 for value in values) / (len(values) - 1)


def mean_ci(values: list[float], level: float = LEVEL) -> tuple[float | None, float | None, float | None]:
    if not values:
        return None, None, None
    centre = mean(values)
    if len(values) < 2:
        return centre, None, None
    half = t_quantile(len(values) - 1, level) * math.sqrt(variance(values) / len(values))
    return centre, centre - half, centre + half


def hedges_g(values: list[float], control: list[float]) -> float | None:
    if len(values) < 1 or len(control) < 1 or len(values) + len(control) < 3:
        return None
    df = len(values) + len(control) - 2
    spread_values = variance(values) * (len(values) - 1) if len(values) > 1 else 0.0
    spread_control = variance(control) * (len(control) - 1) if len(control) > 1 else 0.0
    pooled = math.sqrt((spread_values + spread_control) / df)
    if pooled == 0.0:
        return None
    correction = 1.0 - 3.0 / (4.0 * (len(values) + len(control)) - 9.0)
    return (mean(values) - mean(control)) / pooled * correction


@dataclass
class Finding:
    experiment: str
    quantity: str
    values: list[float]
    control: str | None = None
    control_values: list[float] = field(default_factory=list)
    setting: str | None = None
    rank: int | None = None

    def row(self) -> dict:
        centre, low, high = mean_ci(self.values)
        row = {"experiment": self.experiment, "setting": self.setting, "quantity": self.quantity,
               "n": len(self.values), "mean": centre, "ci_low": low, "ci_high": high, "control": self.control}
        if self.control is not None:
            control_centre, control_low, control_high = mean_ci(self.control_values)
            row.update({"control_n": len(self.control_values), "control_mean": control_centre,
                        "control_ci_low": control_low, "control_ci_high": control_high,
                        "difference": None if centre is None or control_centre is None else centre - control_centre,
                        "hedges_g": hedges_g(self.values, self.control_values)})
        if self.rank is not None:
            row["rank"] = self.rank
        return row


def effect_key(finding: Finding) -> tuple[float, float]:
    row = finding.row()
    difference = abs(row["difference"] or 0.0)
    g = row["hedges_g"]
    if g is None:
        return (math.inf if difference > 0.0 else 0.0, difference)
    return (abs(g), difference)


def rank_sweep(findings: list[Finding], quantity: str) -> list[Finding]:
    of = [finding for finding in findings if finding.quantity == quantity]
    ranked = sorted(of, key=effect_key, reverse=True)
    for rank, finding in enumerate(ranked, start=1):
        finding.rank = rank
    return ranked


def number(value: float | None, digits: int = 1) -> str:
    if value is None:
        return "–"
    if math.isinf(value):
        return "∞"
    return f"{value:.{digits}f}"


def interval(centre: float | None, low: float | None, high: float | None) -> str:
    if centre is None:
        return "–"
    if low is None:
        return number(centre)
    return f"{number(centre)} [{number(low)}, {number(high)}]"


def write_findings(output: Path, findings: list[Finding], sweeps: dict[str, str]) -> None:
    with open(output / "findings.jsonl", "w", encoding="utf-8") as file:
        for finding in findings:
            file.write(json.dumps(finding.row()) + "\n")
    lines = ["# Findings", "",
             f"Mean over the finished seeds with its {LEVEL:.0%} confidence interval (Student's t), and Hedges' g "
             "against the control: positive when the experiment's mean is higher. Generated by "
             "`tools/evo_observe/experiments.py`.", "",
             "| Quantity | Means |", "| --- | --- |"]
    lines += [f"| `{name}` | {meaning} |" for name, meaning in QUANTITIES.items()]
    experiments: list[str] = []
    for finding in findings:
        if finding.experiment not in experiments:
            experiments.append(finding.experiment)
    for name in experiments:
        of = [finding for finding in findings if finding.experiment == name]
        settings: list[str | None] = []
        for finding in of:
            if finding.setting not in settings:
                settings.append(finding.setting)
        for setting in settings:
            rows = [finding.row() for finding in of if finding.setting == setting]
            title = name if setting is None else f"{name}: {setting}"
            control = rows[0]["control"]
            lines += ["", f"## {title}", ""]
            if control is None:
                lines += ["| Quantity | n | Mean [95% CI] |", "| --- | ---: | ---: |"]
                lines += [f"| `{row['quantity']}` | {row['n']} | {interval(row['mean'], row['ci_low'], row['ci_high'])} |"
                          for row in rows]
                continue
            lines += [f"Against `{control}`.", "",
                      "| Quantity | n | Mean [95% CI] | Control [95% CI] | Difference | Hedges' g |",
                      "| --- | ---: | ---: | ---: | ---: | ---: |"]
            for row in rows:
                lines.append(f"| `{row['quantity']}` | {row['n']} | "
                             f"{interval(row['mean'], row['ci_low'], row['ci_high'])} | "
                             f"{interval(row['control_mean'], row['control_ci_low'], row['control_ci_high'])} | "
                             f"{number(row['difference'])} | {number(row['hedges_g'], 2)} |")
        if name in sweeps:
            quantity = sweeps[name]
            ranked = sorted((finding for finding in of if finding.quantity == quantity and finding.rank is not None),
                            key=lambda finding: finding.rank or 0)
            lines += ["", f"## {name}: ranking by `{quantity}`", "",
                      "| Rank | Setting | Mean | Base | Hedges' g |", "| ---: | --- | ---: | ---: | ---: |"]
            for finding in ranked:
                row = finding.row()
                g = row["hedges_g"]
                shown = number(g, 2) if g is not None else ("∞" if row["difference"] else "–")
                lines.append(f"| {finding.rank} | `{finding.setting}` | {number(row['mean'])} | "
                             f"{number(row['control_mean'])} | {shown} |")
    (output / "findings.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
