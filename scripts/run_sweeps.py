#!/usr/bin/env python3
"""Run every experiment behind the README numbers and plots.

    python3 scripts/run_sweeps.py --build build          # all
    python3 scripts/run_sweeps.py --build build --only load speed

Simulation sweeps run in parallel (each run is deterministic, so parallelism does not
change results). Latency measurements run one at a time on an otherwise idle machine.
"""
import argparse
import concurrent.futures as cf
import json
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCHEDS = ["rr", "maxci", "pf", "qos_pf"]


def nrsim(build, cfg, sched, out, seed=42, sets=(), ue_csv=None, bler_csv=None):
    out.parent.mkdir(parents=True, exist_ok=True)
    cmd = [str(build / "nrsim"), "--config", str(ROOT / "configs" / cfg), "--scheduler", sched,
           "--seed", str(seed), "--out", str(out), "--quiet"]
    for k, v in sets:
        cmd += ["--set", f"{k}={v}"]
    if ue_csv:
        cmd += ["--ue-csv", str(ue_csv)]
    if bler_csv:
        cmd += ["--bler-csv", str(bler_csv)]
    subprocess.run(cmd, check=True)
    return out


def sim_jobs(res, only):
    jobs = []
    if "main" in only:
        for s in SCHEDS:
            d = res / "main"
            jobs.append(dict(cfg="uma_200ue_mixed.yaml", sched=s, out=d / f"{s}.json",
                             ue_csv=d / f"{s}_ue.csv", bler_csv=d / f"{s}_bler.csv"))
            d = res / "fullbuf"
            jobs.append(dict(cfg="uma_full_buffer.yaml", sched=s, out=d / f"{s}.json", ue_csv=d / f"{s}_ue.csv"))
    if "load" in only:
        for n in [50, 100, 200, 300, 400, 500]:
            for s in SCHEDS:
                jobs.append(dict(cfg="uma_200ue_mixed.yaml", sched=s, out=res / "load" / f"{s}_{n}.json",
                                 sets=[("ues_per_cell", n), ("duration_s", 6)]))
    if "speed" in only:
        for v in [3, 30, 120]:
            for olla in ["true", "false"]:
                for delay in [4, 16]:
                    tag = f"v{v}_olla{olla}_d{delay}"
                    jobs.append(dict(cfg="speed_test.yaml", sched="pf", out=res / "speed" / f"{tag}.json",
                                     bler_csv=res / "speed" / f"{tag}_bler.csv",
                                     sets=[("speeds_kmh", f"[{v}]"), ("la.olla", olla),
                                           ("cqi.delay_slots", delay), ("kpi.bler_window_slots", 100)]))
    return jobs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default="build", type=Path)
    ap.add_argument("--results", default=ROOT / "results", type=Path)
    ap.add_argument("--only", nargs="*", default=["main", "load", "speed", "latency", "bench"])
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 3))
    args = ap.parse_args()
    build = args.build.resolve()
    res = args.results.resolve()

    jobs = sim_jobs(res, args.only)
    if jobs:
        print(f"running {len(jobs)} simulations on {args.jobs} workers", flush=True)
        with cf.ThreadPoolExecutor(args.jobs) as ex:
            futs = [ex.submit(nrsim, build, **j) for j in jobs]
            for i, f in enumerate(cf.as_completed(futs), 1):
                f.result()
                if i % 10 == 0 or i == len(futs):
                    print(f"  {i}/{len(futs)}", flush=True)

    # Latency: sequential, single thread, nothing else running.
    if "latency" in args.only:
        print("in-situ scheduler latency (1 cell)", flush=True)
        for n in [50, 100, 200, 300, 400, 500]:
            for s in SCHEDS + ["pf_scalar", "pf_naive"]:
                nrsim(build, "latency_1cell.yaml", s, res / "latency" / f"{s}_{n}.json",
                      sets=[("ues_per_cell", n), ("threads", 1)])
    if "bench" in args.only:
        print("synthetic per-call latency (sched_latency)", flush=True)
        # 3 repetitions, keep the median of every statistic (laptop timings are noisy)
        reps = []
        for i in range(3):
            out = subprocess.run([str(build / "sched_latency"), "20000"], check=True, capture_output=True, text=True)
            (res / f"sched_latency_rep{i}.csv").write_text(out.stdout)
            reps.append([line.split(",") for line in out.stdout.strip().splitlines()])
        header = reps[0][0]
        lines = [",".join(header)]
        for k in range(1, len(reps[0])):
            row = reps[0][k][:3]
            for c in range(3, len(header)):
                vals = sorted(float(r[k][c]) for r in reps)
                row.append(f"{vals[1]:.3f}")
            lines.append(",".join(row))
        (res / "sched_latency.csv").write_text("\n".join(lines) + "\n")
        if (build / "bench_scheduler").exists():
            print("google benchmark", flush=True)
            subprocess.run([str(build / "bench_scheduler"), "--benchmark_out=" + str(res / "bench_scheduler.json"),
                            "--benchmark_out_format=json", "--benchmark_repetitions=3",
                            "--benchmark_report_aggregates_only=true"], check=True, stdout=subprocess.DEVNULL)
    print("done", flush=True)


if __name__ == "__main__":
    sys.exit(main())
