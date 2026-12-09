"""Distills observed Evo runs into numbers with their uncertainty, with the standard library only.

Per measured quantity: the mean over seeds, a 95% confidence interval from Student's t, and
Hedges' g against a control. A sensitivity sweep ranks its settings by the absolute g of one
quantity. `experiments.py` runs the experiments; this module only reads and computes, so a
finished output can be distilled again.
"""

from __future__ import annotations

import json
import math
from dataclasses import dataclass, field
from pathlib import Path

# The quantities taken from each seed, in the order of the tables, with what they mean.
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
}
LEVEL = 0.95


def read_jsonl(path: Path) -> list[dict]:
    if not path.exists():
        return []
    return [json.loads(line) for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]


def seed_quantities(runs: list[dict], rows: list[dict], flows: list[dict] | None = None) -> dict[str, list[float]]:
    """Per quantity a value per finished seed, in seed order, from runs.jsonl, summary.jsonl and flows.jsonl.

    A seed that failed or ran out of time is left out: it has no last observation to measure. The
    efficiencies come from flows.jsonl, which only runs of --ecology flow write; a seed without one, or
    whose level below took in nothing, has none.
    """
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
    return values


def read_observation(directory: Path) -> dict[str, list[float]]:
    """seed_quantities of an output directory of observe_seeds."""
    return seed_quantities(read_jsonl(directory / "runs.jsonl"), read_jsonl(directory / "summary.jsonl"),
                           read_jsonl(directory / "flows.jsonl"))


def t_two_sided(t: float, df: int) -> float:
    """P(|T| < t) for Student's t with df degrees of freedom (Abramowitz and Stegun 26.7.3 and 26.7.4).

    Exact finite sums for whole df, so no incomplete beta function is needed.
    """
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
    """The t with P(|T| < t) = level, found by bisection: 12.706 for df 1 and 95%."""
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
    """The sample variance, over n - 1."""
    centre = mean(values)
    return sum((value - centre) ** 2 for value in values) / (len(values) - 1)


def mean_ci(values: list[float], level: float = LEVEL) -> tuple[float | None, float | None, float | None]:
    """Mean and its confidence interval; no interval from a single seed, nothing from none."""
    if not values:
        return None, None, None
    centre = mean(values)
    if len(values) < 2:
        return centre, None, None
    half = t_quantile(len(values) - 1, level) * math.sqrt(variance(values) / len(values))
    return centre, centre - half, centre + half


def hedges_g(values: list[float], control: list[float]) -> float | None:
    """Hedges' g: Cohen's d with the pooled standard deviation, times 1 - 3 / (4 (n1 + n2) - 9).

    None when it is undefined: fewer than three seeds in all, or no spread in either group
    (then the difference of the means says all there is).
    """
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
    """One quantity of one experiment, against its control if it has one."""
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
    """How far a setting moves its quantity: |g| first, and an undefined g with a difference of the means
    (no spread in either group, but apart) counts as infinitely far; then the absolute difference."""
    row = finding.row()
    difference = abs(row["difference"] or 0.0)
    g = row["hedges_g"]
    if g is None:
        return (math.inf if difference > 0.0 else 0.0, difference)
    return (abs(g), difference)


def rank_sweep(findings: list[Finding], quantity: str) -> list[Finding]:
    """The sweep's findings of one quantity, farthest first, each with its rank (ties keep the file's order)."""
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
    """findings.jsonl, a line per finding, and findings.md, a table per experiment and a ranking per sweep.

    sweeps maps a sweep's name to the quantity it ranks by.
    """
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
