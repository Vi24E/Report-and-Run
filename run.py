#!/usr/bin/env python3
"""Measure the 192 fixed graph instances and write both manuscript tables."""

import argparse
import csv
import os
import subprocess
import tempfile
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SIZES = (1024, 2048, 4096)
DEGREES = (1.5, 2, 4, 8)
TRIALS = 16
FIRST_SEED = 202612020000
ALGORITHMS = ("dijkstra2", "dijkstra4", "dijkstra_fib", "rr", "blocked32")


@dataclass(frozen=True)
class Case:
    n: int
    rho: float
    trial: int
    seed: int

    @property
    def m(self):
        return int(self.n * self.rho)


def experiment_cases():
    cases = []
    for n in SIZES:
        for rho in DEGREES:
            for trial in range(TRIALS):
                cases.append(Case(n, rho, trial, FIRST_SEED + len(cases)))
    return cases


def run_case(executable, case):
    command = [str(executable), str(case.n), str(case.m), str(case.seed)]
    process = subprocess.run(command, capture_output=True, text=True)
    if process.returncode:
        raise RuntimeError(f"{case}: {process.stderr.strip() or process.returncode}")

    rows = []
    for algorithm, comparisons, additions, fallbacks in csv.reader(process.stdout.splitlines()):
        rows.append({
            "n": case.n, "m": case.m, "rho": case.rho,
            "trial": case.trial, "seed": case.seed, "algorithm": algorithm,
            "finite_comparisons": int(comparisons), "additions": int(additions),
            "fallbacks": int(fallbacks),
        })
    if [row["algorithm"] for row in rows] != list(ALGORITHMS):
        raise RuntimeError(f"incomplete solver output for {case}")
    return rows


def summarize(rows):
    groups = defaultdict(list)
    for row in rows:
        groups[row["n"], row["rho"], row["algorithm"]].append(row)

    summary = {}
    for n in SIZES:
        for rho in DEGREES:
            for algorithm in ALGORITHMS:
                group = groups[n, rho, algorithm]
                if {r["trial"] for r in group} != set(range(TRIALS)) or len(group) != TRIALS:
                    raise ValueError(f"incomplete trials for {(n, rho, algorithm)}")
                denominator = n * n * TRIALS
                summary[n, rho, algorithm] = {
                    "n": n, "rho": rho, "algorithm": algorithm, "trials": TRIALS,
                    "comparisons_per_n2": sum(r["finite_comparisons"] for r in group) / denominator,
                    "additions_per_n2": sum(r["additions"] for r in group) / denominator,
                    "fallbacks": sum(r["fallbacks"] for r in group),
                }
    return summary


def save_csv(path, rows):
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)


def manuscript_tables(summary):
    """Match the two existing tables, with arithmetic means rounded only for display."""
    headers = ("Dijkstra (2-ary)", "Dijkstra (4-ary)", "Dijkstra (Fib)", "R&R", "Blocked (B=32)")
    lines = []
    for metric, title in (("comparisons_per_n2", "Finite real comparisons"),
                          ("additions_per_n2", "Real additions")):
        # The existing addition table combines the three Dijkstra columns.
        # Retain separate columns if their displayed values ever differ.
        combine = metric == "additions_per_n2" and all(
            len({format(summary[n, rho, a][metric], ".2f") for a in ALGORITHMS[:3]}) == 1
            for n in SIZES for rho in DEGREES
        )
        columns = ("Dijkstra (2-ary / 4-ary / Fib)", *headers[3:]) if combine else headers
        algorithms = (ALGORITHMS[0], *ALGORITHMS[3:]) if combine else ALGORITHMS
        lines.extend([f"## {title} per n² (16 trials)", "",
                      "| n | ρ | " + " | ".join(columns) + " |",
                      "|" + "---:|" * (2 + len(columns))])
        for n in SIZES:
            for rho in DEGREES:
                values = [format(summary[n, rho, a][metric], ".2f") for a in algorithms]
                lines.append(f"| {n} | {rho:g} | " + " | ".join(values) + " |")
        lines.append("")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=1,
                        help="number of graphs to process concurrently (default: 1)")
    args = parser.parse_args()
    if args.jobs < 1:
        parser.error("--jobs must be positive")

    cases = experiment_cases()
    with tempfile.TemporaryDirectory(dir=ROOT, prefix=".run-") as temporary:
        stage = Path(temporary)
        executable = stage / "benchmark"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3",
                        str(ROOT / "benchmark.cpp"), "-o", str(executable)], check=True)
        rows = []
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            results = pool.map(lambda case: run_case(executable, case), cases)
            for index, measured in enumerate(results, 1):
                rows.extend(measured)
                if index % 8 == 0:
                    print(f"{index}/{len(cases)} graphs verified", flush=True)

        summary = summarize(rows)
        save_csv(stage / "results.csv", rows)
        save_csv(stage / "summary.csv", list(summary.values()))
        (stage / "tables.md").write_text(manuscript_tables(summary), encoding="utf-8")
        for name in ("results.csv", "summary.csv", "tables.md"):
            (stage / name).replace(ROOT / name)


if __name__ == "__main__":
    main()
