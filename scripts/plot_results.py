#!/usr/bin/env python3
"""Turn results/ into docs/img/*.png and results/tables.md.

    python3 scripts/plot_results.py
"""
import csv
import json
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
RES = ROOT / "results"
IMG = ROOT / "docs" / "img"

SCHEDS = ["rr", "maxci", "pf", "qos_pf"]
LABEL = {"rr": "Round-robin", "maxci": "Max-C/I", "pf": "PF", "qos_pf": "QoS-aware PF",
         "pf_scalar": "PF (SoA, scalar)", "pf_naive": "PF (naive)"}
# Categorical slots in fixed order (validated reference palette, light mode)
COLOR = {"rr": "#257de0", "maxci": "#f47230", "pf": "#00b894", "qos_pf": "#f2a600",
         "pf_scalar": "#ee7fac", "pf_naive": "#6a4ce2"}
TEXT, TEXT2, GRID = "#191919", "#666666", "#e6e6e6"

plt.rcParams.update({
    "font.size": 10, "axes.edgecolor": TEXT2, "axes.labelcolor": TEXT, "xtick.color": TEXT2,
    "ytick.color": TEXT2, "axes.grid": True, "grid.color": GRID, "grid.linewidth": 0.8,
    "axes.spines.top": False, "axes.spines.right": False, "lines.linewidth": 2, "legend.frameon": False,
    "figure.dpi": 130, "savefig.bbox": "tight",
})


def load(p):
    return json.loads(Path(p).read_text())


def read_csv(p):
    with open(p) as f:
        return list(csv.DictReader(f))


def save(fig, name):
    IMG.mkdir(parents=True, exist_ok=True)
    fig.savefig(IMG / name)
    plt.close(fig)
    print("wrote", IMG / name)


def cdf_plot():
    fig, axes = plt.subplots(1, 2, figsize=(11, 4))
    for ax, sub, cls, title in [(axes[0], "fullbuf", None, "Full buffer, 3 cells x 50 UEs (QoS-PF = PF here)"),
                                (axes[1], "main", "full_buffer", "Mixed traffic: best-effort (full-buffer) UEs")]:
        for s in SCHEDS:
            rows = read_csv(RES / sub / f"{s}_ue.csv")
            t = np.sort([float(r["thr_mbps"]) for r in rows if cls is None or r["class"] == cls])
            y = np.arange(1, len(t) + 1) / len(t)
            ax.plot(np.maximum(t, 1e-3), y, color=COLOR[s], label=LABEL[s])
        ax.set_xscale("log")
        ax.set_xlabel("User throughput (Mbps, log)")
        ax.set_ylabel("CDF")
        ax.set_title(title, color=TEXT, fontsize=10, loc="left")
        ax.axhline(0.05, color=TEXT2, lw=0.8, ls=":")
        ax.text(ax.get_xlim()[0] * 1.1, 0.07, "5th percentile", color=TEXT2, fontsize=8)
    axes[0].legend(loc="upper left")
    save(fig, "cdf_user_throughput.png")


def bler_plot():
    fig, ax = plt.subplots(figsize=(8, 4))
    runs = [("v3_ollatrue_d4", "3 km/h, OLLA", "#257de0", "-"),
            ("v120_ollatrue_d4", "120 km/h, OLLA", "#f47230", "-"),
            ("v120_ollatrue_d16", "120 km/h, OLLA, 8 ms CQI delay", "#00b894", "-"),
            ("v120_ollafalse_d4", "120 km/h, no OLLA", "#6a4ce2", "--")]
    for tag, lab, col, ls in runs:
        rows = read_csv(RES / "speed" / f"{tag}_bler.csv")
        med = np.median([int(r["first_tx"]) for r in rows])
        rows = [r for r in rows if int(r["first_tx"]) >= 0.5 * med]  # drop partial windows
        t = [float(r["t_s"]) for r in rows]
        b = [100 * float(r["bler"]) for r in rows]
        ax.plot(t, b, color=col, ls=ls, label=lab, lw=1.6)
    ax.axhspan(9, 11, color="#e6e6e6", zorder=0)
    ax.axhline(10, color=TEXT2, lw=0.8)
    ax.set_ylabel("First-transmission BLER (%)")
    ax.set_xlabel("Time (s), 50 ms windows")
    ax.set_title("OLLA pulls BLER to the 10% target; without it stale CQI overshoots", color=TEXT,
                 fontsize=10, loc="left")
    ax.set_ylim(0, 85)
    ax.legend(loc="center right")
    save(fig, "bler_convergence.png")


def latency_plot():
    rows = read_csv(RES / "sched_latency.csv")
    fig, axes = plt.subplots(1, 2, figsize=(11, 4), sharey=True)
    order = ["pf_naive", "pf_scalar", "pf", "qos_pf", "maxci", "rr"]
    for ax, q, title in [(axes[0], "p50_us", "median"), (axes[1], "p99_us", "p99")]:
        for s in order:
            r = [x for x in rows if x["scheduler"] == s]
            n = [int(x["n_ue"]) for x in r]
            v = [float(x[q]) for x in r]
            ax.plot(n, v, color=COLOR[s], marker="o", ms=4, label=LABEL[s])
        ax.axhline(50, color=TEXT2, ls=":", lw=1)
        ax.text(55, 54, "50 us target (10% of slot)", color=TEXT2, fontsize=8)
        ax.set_yscale("log")
        ax.set_xlabel("UEs in the cell")
        ax.set_title(f"Scheduling time per slot, {title}", color=TEXT, fontsize=10, loc="left")
    axes[0].set_ylabel("Microseconds (log)")
    axes[1].legend(loc="upper left", bbox_to_anchor=(1.02, 1), fontsize=8)
    save(fig, "latency_vs_ues.png")


def load_plot():
    ns = [50, 100, 200, 300, 400, 500]
    metrics = [("cell_throughput_mbps", "Cell throughput (Mbps)"),
               ("fb_p5", "5th pct best-effort user (Mbps)"),
               ("voice_p99", "Voice p99 delay (ms, log; Max-C/I drops most)"),
               ("gbr", "Video users meeting GBR (%)")]
    fig, axes = plt.subplots(2, 2, figsize=(11, 7))
    for ax, (key, title) in zip(axes.flat, metrics):
        for s in SCHEDS:
            vals = []
            for n in ns:
                j = load(RES / "load" / f"{s}_{n}.json")
                vals.append({"cell_throughput_mbps": j["cell_throughput_mbps"],
                             "fb_p5": j["classes"]["full_buffer"]["p5_mbps"],
                             "voice_p99": j["voice"]["delay_p99_ms"],
                             "gbr": j["video"]["gbr_satisfied_pct"]}[key])
            ax.plot(ns, vals, color=COLOR[s], marker="o", ms=4, label=LABEL[s])
        if key == "voice_p99":
            ax.set_yscale("log")
        ax.set_title(title, color=TEXT, fontsize=10, loc="left")
        ax.set_xlabel("UEs per cell")
    axes[0, 0].legend(fontsize=8)
    fig.suptitle("Load sweep, mixed traffic, 3 cells", color=TEXT, x=0.07, ha="left")
    fig.tight_layout()
    save(fig, "load_sweep.png")


def speed_plot():
    vs = [3, 30, 120]
    fig, axes = plt.subplots(1, 2, figsize=(11, 4))
    cases = [("true", 4, "OLLA, 2 ms CQI delay", "#257de0"), ("false", 4, "no OLLA, 2 ms", "#f47230"),
             ("true", 16, "OLLA, 8 ms CQI delay", "#00b894"), ("false", 16, "no OLLA, 8 ms", "#f2a600")]
    w = 0.2
    for i, (olla, d, lab, col) in enumerate(cases):
        thr, bl = [], []
        for v in vs:
            j = load(RES / "speed" / f"v{v}_olla{olla}_d{d}.json")
            thr.append(j["cell_throughput_mbps"])
            bl.append(100 * j["link"]["bler_first_tx"])
        x = np.arange(len(vs)) + (i - 1.5) * w
        axes[0].bar(x, thr, w * 0.9, color=col, label=lab)
        axes[1].bar(x, bl, w * 0.9, color=col, label=lab)
    for ax in axes:
        ax.set_xticks(range(len(vs)), [f"{v} km/h" for v in vs])
        ax.grid(axis="x", visible=False)
    axes[0].set_title("Cell throughput (Mbps), PF, full buffer", color=TEXT, fontsize=10, loc="left")
    axes[1].set_title("First-transmission BLER (%)", color=TEXT, fontsize=10, loc="left")
    axes[1].axhline(10, color=TEXT2, ls=":", lw=1)
    axes[0].legend(fontsize=8, loc="lower left")
    save(fig, "speed_sweep.png")


def tables():
    out = []
    lat_insitu = {}
    for s in SCHEDS + ["pf_scalar", "pf_naive"]:
        for n in [50, 200, 500]:
            p = RES / "latency" / f"{s}_{n}.json"
            if p.exists():
                lat_insitu[(s, n)] = load(p)["sched_latency_us"]

    def main_table(sub, title, cls):
        out.append(f"### {title}\n")
        out.append("| Scheduler | Cell throughput (Mbps) | 5th-pct user throughput (Mbps) | Jain's fairness "
                   "| Voice packets late (%) | Video users at GBR (%) | First-tx BLER | p99 scheduling time (us) |")
        out.append("|---|---:|---:|---:|---:|---:|---:|---:|")
        for s in SCHEDS:
            j = load(RES / sub / f"{s}.json")
            c = j["classes"][cls]
            voice = f"{j['voice']['late_pct']:.2f}" if j["voice"]["packets"] else "-"
            gbr = f"{j['video']['gbr_satisfied_pct']:.0f}" if j["video"]["packets"] else "-"
            out.append(f"| {LABEL[s]} | {j['cell_throughput_mbps']:.1f} | {c['p5_mbps']:.3f} | {c['jain']:.3f} | "
                       f"{voice} | {gbr} | {j['link']['bler_first_tx']:.3f} | {j['sched_latency_us']['p99']:.1f} |")
        out.append("")

    main_table("main", "Mixed traffic: 3 cells x 200 UEs, 10 s (5th pct and Jain over full-buffer UEs)",
               "full_buffer")
    main_table("fullbuf", "Full buffer: 3 cells x 50 UEs, 10 s", "all")

    rows = read_csv(RES / "sched_latency.csv")
    get = {(r["scheduler"], int(r["n_ue"])): r for r in rows}
    out.append("### Optimisation: PF scheduling time per slot, 273 PRBs / 18 RBGs, 16 DCIs (synthetic, 20k calls, median of 3 runs)\n")
    out.append("| UEs | naive p50 / p99 (us) | SoA scalar p50 / p99 | SoA + AVX2 p50 / p99 | speed-up p50 | speed-up p99 |")
    out.append("|---:|---:|---:|---:|---:|---:|")
    for n in [50, 200, 500]:
        a, b, c = get[("pf_naive", n)], get[("pf_scalar", n)], get[("pf", n)]
        out.append(f"| {n} | {float(a['p50_us']):.1f} / {float(a['p99_us']):.1f} | "
                   f"{float(b['p50_us']):.1f} / {float(b['p99_us']):.1f} | "
                   f"{float(c['p50_us']):.1f} / {float(c['p99_us']):.1f} | "
                   f"{float(a['p50_us']) / float(c['p50_us']):.1f}x | {float(a['p99_us']) / float(c['p99_us']):.1f}x |")
    out.append("")
    if lat_insitu:
        out.append("### In-simulator scheduling time (1 cell, mixed traffic, 5 s = 10k slots)\n")
        out.append("| Scheduler | 50 UEs p50 / p99 (us) | 200 UEs p50 / p99 | 500 UEs p50 / p99 |")
        out.append("|---|---:|---:|---:|")
        for s in SCHEDS + ["pf_scalar", "pf_naive"]:
            cells = []
            for n in [50, 200, 500]:
                l = lat_insitu.get((s, n))
                cells.append(f"{l['p50']:.1f} / {l['p99']:.1f}" if l else "-")
            out.append(f"| {LABEL[s]} | " + " | ".join(cells) + " |")
        out.append("")

    out.append("### Speed and CQI staleness (PF, full buffer, 3 cells x 30 UEs)\n")
    out.append("| Speed | CQI delay | OLLA | Cell throughput (Mbps) | First-tx BLER | Residual BLER |")
    out.append("|---:|---:|---|---:|---:|---:|")
    for v in [3, 30, 120]:
        for d in [4, 16]:
            for olla in ["true", "false"]:
                j = load(RES / "speed" / f"v{v}_olla{olla}_d{d}.json")
                out.append(f"| {v} km/h | {d * 0.5:g} ms | {'on' if olla == 'true' else 'off'} | "
                           f"{j['cell_throughput_mbps']:.1f} | {j['link']['bler_first_tx']:.3f} | "
                           f"{j['link']['residual_bler']:.4f} |")
    out.append("")
    (RES / "tables.md").write_text("\n".join(out))
    print("wrote", RES / "tables.md")


if __name__ == "__main__":
    cdf_plot()
    bler_plot()
    latency_plot()
    load_plot()
    speed_plot()
    tables()
