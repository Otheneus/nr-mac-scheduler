# nr-mac-scheduler

A 5G NR base-station downlink MAC scheduler simulator in modern C++20.

Every 0.5 ms slot the scheduler decides which users get which radio resources and at what
rate, using the real 3GPP TS 38.214 CQI/MCS/TBS tables, a TR 38.901 UMa channel with
time-correlated frequency-selective fading, HARQ with soft combining, OLLA link adaptation
and VoNR / video / FTP traffic with QoS. The scheduler itself is engineered for the
real-time budget: struct-of-arrays state, AVX2 metric kernel, top-K selection and zero heap
allocation per slot.

```
./nrsim --config configs/uma_200ue_mixed.yaml --scheduler qos_pf --seed 42
```

## Results

All numbers come from `scripts/run_sweeps.py` (raw JSON/CSV in `results/`, tables in
`results/tables.md`), seed 42, Intel i9-13900H laptop under WSL2, GCC 13 `-O3`.

### Main table: 3 cells × 200 UEs, mixed traffic, 10 s (20 000 slots per cell)

Traffic mix per cell: 60 VoNR, 10 CBR video (2-8 Mbps), 70 FTP model 3 and 60 full-buffer
users; speeds 3/30/120 km/h; 16 DCIs per slot. The user-throughput percentile and Jain are
over the full-buffer users (the only ones whose throughput is set by the scheduler rather
than by their own demand). Scheduling time is the in-simulator wall time of `schedule()`.

| Scheduler | Cell throughput (Mbps) | 5th-percentile user throughput (Mbps) | Jain's fairness | Voice packets late (%) | Video users at GBR (%) | p99 scheduling time (µs) |
|---|---:|---:|---:|---:|---:|---:|
| Round-robin | 117.5 | 0.133 | 0.612 | 0.00 | 3 | 4.1 |
| Max-C/I | 485.2 | 0.000 | 0.053 | 83.58 | 0 | 23.1 |
| PF | 173.7 | **0.168** | **0.670** | 0.00 | 10 | 24.1 |
| QoS-aware PF | 99.0 | 0.030 | 0.516 | 0.00 | **83** | 28.7 |

Full buffer only (3 cells × 50 UEs): RR 133.8 Mbps / p5 0.292 Mbps / Jain 0.568,
Max-C/I 474.6 / 0.000 / 0.077, PF 201.7 / **0.346** / **0.640** (QoS-PF is identical to PF
there).

How to read it:

- **Max-C/I** gets 2.8× PF's cell throughput by serving almost only the users near the
  site: about 60% of full-buffer users get nothing, and 84% of voice packets miss the
  100 ms budget and are dropped.
- **PF** beats round-robin on *both* throughput (+48%) and the cell edge (+26% at the 5th
  percentile): frequency-selective PF puts each user on its own fading peaks.
- **QoS-aware PF** keeps voice at a p99 delay of 1 ms and lifts video users meeting their GBR
  from 10% to 83%. That is not free: cell-edge video users need a large share of the
  carrier to get 2-8 Mbps, so best-effort throughput drops (cell 174 → 99 Mbps). The GBR
  boost only applies to bearers whose GBR fits in ≤ 20% of the carrier at their current
  rate, a crude admission control; without it the cell dropped to 76 Mbps.
- Voice is light load (60 B every 20 ms), so only Max-C/I ever makes it late. The load sweep
  shows round-robin's voice p99 delay growing from 1.5 to 22 ms while both PF variants stay
  at ≤ 1 ms. An early QoS-PF version let GBR video outrank voice and voice p99 sat at 50 ms
  (the urgency threshold); voice (5QI 1) now has strict priority over video (5QI 2).

### Plots

| | |
|---|---|
| ![CDF](docs/img/cdf_user_throughput.png) | ![Load sweep](docs/img/load_sweep.png) |
| User throughput CDF. Max-C/I starves most users; PF moves the whole curve right of RR. | Load sweep 50 → 500 UEs per cell. PF's video GBR collapses past 50 UEs (40% at 100, 0% from 300); QoS-PF keeps 80-93% up to 300 UEs and 64% at 500. |
| ![BLER](docs/img/bler_convergence.png) | ![Speed](docs/img/speed_sweep.png) |
| OLLA converges in ~0.5 s and holds 10% even at 120 km/h with 8 ms old CQI; without OLLA stale CQI gives 73% BLER. | Stale CQI costs 54% of the throughput from 3 to 120 km/h. OLLA brings BLER back to 10% and recovers up to 7% throughput. |

Speed and CQI staleness (PF, full buffer, 3 cells × 30 UEs):

| Speed | CQI delay | Throughput, OLLA on (Mbps) | Throughput, OLLA off | BLER, OLLA on | BLER, OLLA off |
|---:|---:|---:|---:|---:|---:|
| 3 km/h | 2 ms | 227.3 | 229.4 | 0.105 | 0.025 |
| 30 km/h | 2 ms | 193.4 | 191.3 | 0.111 | 0.273 |
| 30 km/h | 8 ms | 150.9 | 140.5 | 0.114 | 0.473 |
| 120 km/h | 2 ms | 104.7 | 99.0 | 0.110 | 0.729 |
| 120 km/h | 8 ms | 104.5 | 97.8 | 0.109 | 0.731 |

At 3 km/h the CQI is accurate and the 10% target is slightly *worse* than no OLLA
(2.5% BLER): 10% is a robustness target, not the throughput optimum for slow users. At
120 km/h the channel decorrelates within the 5 ms report period, so 2 ms and 8 ms delay look
the same: the CQI is equally stale either way.


## What it models

```
 traffic generators ──► per-UE packet buffers ──┐
 (VoNR / CBR video /     (arrival time, voice   │
  FTP model 3 / full)     deadline drops)       ▼
                                      ┌──────────────────────┐
 channel model ──► SINR per subband ──► CQI report (periodic, │
 (38.901 UMa PL,    + inter-cell      │  delayed) ──► gNB view │
  shadowing, O2I,     interference    │                       │
  Jakes fading)                       │   SCHEDULER (1 slot)   │
                                      │  retx ► urgent voice ► │
                 OLLA offset ────────►│  metric ► top-K ► RBGs │
                     ▲                └──────────┬────────────┘
                     │                PRBs + MCS + TBS (38.214)
                     │                           ▼
                 ACK/NACK ◄── HARQ (16 proc, K1, chase/IR) ◄── BLER(SINR_eff, MCS)
                                                 │
                                                 ▼
                                   delivered bits ──► KPIs
```

Fixed numerology: μ = 1 (30 kHz SCS, 14 symbols, 0.5 ms slot), 100 MHz = 273 PRBs,
FR1 at 3.5 GHz. 1-3 cells, up to thousands of UEs per cell, any duration.

| Block | Model |
|---|---|
| Deployment | 1-3 sites, ISD 500 m, 25 m BS / 1.5 m UE, 49 dBm, 8 dBi, NF 7 dB. UEs dropped around their site and kept only if that site is their strongest server. 80% indoor. |
| Path loss | TR 38.901 UMa LOS/NLOS with the LOS probability, log-normal shadowing (4 / 6 dB), low-loss O2I penetration (glass + concrete, plus indoor distance). |
| Fast fading | 6-tap exponential PDP (300 ns delay spread) → independent-ish subbands; each tap is AR(1) with ρ = J0(2π f_D Δt) (Jakes). 3 / 30 / 120 km/h. |
| SINR | Per UE per subband; interference from the other sites at full load; 30 dB impairment ceiling (EVM). |
| CSI | Subband CQI (16 PRBs) from the 38.214 CQI table 1 or 2, every `period_slots`, arriving `delay_slots` later. |
| Link adaptation | CQI → SINR → OLLA offset → MCS (38.214 MCS table 1 / 2) → TBS (38.214 §5.1.3.2, exact). |
| PHY abstraction | Capacity-mean effective SINR over the allocated RBGs; per-MCS sigmoid BLER curve (10% at the MCS's attenuated-Shannon point, 3/dB slope) and BLER = 1 beyond Shannon. |
| OLLA | ±step from first-transmission ACK/NACK, up = down·t/(1-t) so the equilibrium is exactly the target (10%). Frozen while the MCS is pinned at a table edge. |
| HARQ | 16 processes per UE, up to 4 transmissions, ACK after K1 = 4 slots, chase combining (SINR sum) or IR (mutual-information sum). Retransmissions first. |
| Traffic | VoNR: 60 B every 20 ms, 100 ms budget, late packets dropped (5QI 1). Video: CBR 2-8 Mbps, 1500 B packets, 150 ms budget, GBR (5QI 2). FTP model 3: Poisson arrivals, log-normal file sizes (mean 0.5 MB, max 5 MB). Full buffer. |
| PDCCH | At most `pdcch_max_ue` (default 16) DCIs per slot. |

### Schedulers (one interface, `include/nrsim/scheduler.hpp`)

| Name | Behaviour |
|---|---|
| `rr` | Round-robin over users with data, K per slot, equal contiguous RBG chunks. Baseline. |
| `maxci` | Highest estimated rate per subband. Maximum throughput, starves the cell edge. |
| `pf` | Proportional fair, metric = subband rate ÷ EWMA throughput (100-slot window), frequency-selective. |
| `qos_pf` | Tiers: HARQ retx → voice past half its delay budget (oldest first, on its best subbands) → PF weighted by QoS (voice by head-of-line delay, video ×1000 while below GBR). Closest to a product scheduler. |
| `pf_scalar` | `pf` with the AVX2 kernel disabled (same SoA code). |
| `pf_naive` | `pf` written the obvious way: heap objects per user per slot, `std::vector`s, full `std::sort` of users and of all (user, RBG) pairs. Same decisions bit-for-bit, used as the "before". |

All frequency-selective schedulers share one allocator: each RBG goes to the candidate with
the highest metric on that RBG whose buffer is not yet covered, best pair first.

## Performance engineering

The scheduler gets microseconds, not milliseconds. What the optimised path does:

- **Struct-of-arrays UE state.** Subband SINR estimates are stored `[subband][ue]`, so one
  AVX2 register holds 8 users of the same subband. OLLA offsets, averages, buffers,
  eligibility: flat arrays padded to a multiple of 8.
- **AVX2 metric kernel** (`src/schedulers/metric_kernel.cpp`): add OLLA, quantise to a
  0.05 dB LUT index, `vpgatherdd` the spectral efficiency, running max over subbands,
  multiply by the PF weight. The scalar path does the same float operations in the same
  order (`-ffp-contract=off`) and a test checks the two are bit-identical. Runtime CPU
  dispatch, scalar fallback.
- **Top-K, not sort.** `std::nth_element` picks the K = PDCCH-budget best users out of
  hundreds, then only K are sorted.
- **No sort for the RBG assignment.** Instead of sorting all K×18 (user, RBG) pairs, keep
  the best still-hungry user per RBG and take the best RBG repeatedly; it gives the same
  answer as the sorted greedy (tested against `pf_naive`) at O(K·RBG).
- **Lookup tables** for SINR → MCS / spectral efficiency / capacity, and a TBS cache for
  every (MCS, PRB count).
- **Zero heap allocations per slot.** All scratch is sized at construction. A test replaces
  global `operator new` and asserts zero allocations across 500 slots for every
  optimised scheduler (and > 0 for the naive one).

### Measured

![Latency](docs/img/latency_vs_ues.png)

Per-call scheduling time on a synthetic cell (273 PRBs, 18 RBGs, 16 DCIs, 80% full-buffer
users), 20 000 calls each, median of 3 runs (`./build/sched_latency`):

| UEs | naive PF p50 / p99 (µs) | SoA scalar p50 / p99 | SoA + AVX2 p50 / p99 | speed-up p50 | speed-up p99 |
|---:|---:|---:|---:|---:|---:|
| 50 | 35.3 / 119.6 | 7.2 / 17.2 | 6.0 / 14.8 | 5.8× | 8.1× |
| 200 | 90.6 / 224.8 | 13.0 / 29.4 | 9.3 / 25.1 | 9.7× | 9.0× |
| 500 | 201.0 / 420.8 | 26.4 / 83.6 | 15.6 / 47.0 | **12.9×** | **9.0×** |

**PF at 500 UEs: 15.6 µs median and 47 µs p99 (3% / 9% of the 500 µs slot), 12.9× faster
than the naive version.** The p99 is noisy on a laptop: the three runs gave 34, 47 and
61 µs, while the median moved by less than 1 µs. Inside the full simulator (1 cell, mixed
traffic, 10k slots) PF takes 9.5 / 31 µs (p50 / p99) at 200 UEs and 16.7 / 51 µs at
500 UEs; QoS-PF adds 1-4 µs at the median for its voice/GBR tiers. Round-robin is ~1.5 µs
at any size.

Where the time went: the first optimised version still took ~22 µs at 50 UEs. Profiling
showed 10 µs spent sorting the 288 (user, RBG) pairs and several µs in `pow`/`log2` for
MCS selection; the incremental argmax and the capacity LUT brought it to 6 µs. The AVX2
kernel matters at scale: the scalar SoA version is 1.7× slower at 500 UEs (strided
`[subband][ue]` reads without gathers).


## Validation (GoogleTest, 49 tests)

| Property | Test |
|---|---|
| TBS matches 38.214 | Hand-worked §5.1.3.2 cases through every branch (table lookup, `R ≤ 1/4`, multi-CB, single-CB), the `N'_RE ≤ 156` cap, and the known peaks 319 784 bits (1 layer) / 1 277 992 bits (4 layers) for 273 PRBs at 256QAM MCS 27. |
| Shannon bound | No decoded TB carries more bits than the Shannon capacity of the resources it used (all attempts); cell throughput < Shannon sum. |
| Fairness | With identical flat channels and full buffers PF serves users in exactly the round-robin order (each user exactly 50 times in 600 slots, never twice in a row); in the full simulator PF and RR give Jain > 0.999 and the same cell throughput within 3%. |
| HARQ | Unit: NACK → retx until ACK or the 4th attempt, then drop; chase / IR combining. System: `new TBs = ACKed + dropped + still open`, `NACKs below max = retx sent + retx queued`, and bytes balance exactly: `arrived = delivered + HARQ-lost + late-dropped + overflow + buffered + in HARQ`. |
| OLLA | First-transmission BLER (where the MCS is not pinned at a table edge) converges to 10% ± 1% across 3/30 km/h users; without OLLA it misses by > 2 points. |
| Determinism | Same seed → identical results bit-for-bit (also serial vs one thread per cell); different seed → different results. |
| Optimised = naive | `pf`, `pf_scalar` and `pf_naive` produce identical allocations for 1500 slots and identical end-to-end results. |
| Scheduler invariants | PDCCH limit, no RBG or UE used twice, retransmissions first, urgent voice first in QoS-PF, Max-C/I picks the best channel. |

CI (GitHub Actions): GCC and Clang Release builds with tests, a smoke run and a short
benchmark, plus ASan + UBSan builds of the full test suite with both compilers.

## Build and run

Needs CMake ≥ 3.20 and a C++20 compiler (GCC 13 / Clang 18 tested). GoogleTest and Google
Benchmark are fetched by CMake.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build                     # tests
./build/nrsim --config configs/uma_200ue_mixed.yaml --scheduler qos_pf --seed 42 \
    --out run.json --ue-csv ues.csv --bler-csv bler.csv
./build/nrsim --config configs/uma_full_buffer.yaml --scheduler pf --set ues_per_cell=100
./build/bench_scheduler                    # Google Benchmark, 50/200/500 UEs
./build/sched_latency                      # per-call p50/p99 for every scheduler

pip install matplotlib numpy
python3 scripts/run_sweeps.py --build build   # all experiments -> results/
python3 scripts/plot_results.py               # -> docs/img/*.png, results/tables.md
```

Any config key can be overridden with `--set key=value` (`cells`, `ues_per_cell`,
`duration_s`, `speeds_kmh=[3,120]`, `traffic.voice`, `cqi.delay_slots`, `la.olla`,
`harq.combining=ir`, `sched.pdcch_max_ue`, ...; see `src/config.cpp`). Output is a JSON
summary (throughput per traffic class with percentiles and Jain, voice/video delay, BLER,
HARQ counts, scheduling latency, byte balance), optional per-UE CSV and BLER time series.

## Repo layout

```
include/nrsim/   channel, link_adaptation, harq, traffic, scheduler, kpi, sim, config, rng
src/             tbs.cpp, link_adaptation.cpp, channel.cpp, traffic.cpp, sim.cpp, kpi.cpp
src/schedulers/  rr, maxci, pf, qos_pf, pf_naive, metric_kernel (AVX2), common
tables/          38.214 CQI / MCS / TBS tables as constexpr arrays
bench/           Google Benchmark + per-call latency percentiles
tests/           GoogleTest suites
scripts/         run_sweeps.py, plot_results.py
configs/         scenario YAML
results/         raw JSON/CSV behind every number here
docs/img/        plots
```

## Limitations

- **Single layer, no MIMO or beamforming.** Omni sites, one cell per site; real macro
  sites are 3-sector with 64T64R arrays, so absolute throughput is far below a commercial
  cell. Relative scheduler behaviour is the point.
- **Simplified PHY.** Sigmoid BLER curves around an attenuated-Shannon threshold with a
  capacity-mean effective SINR, not link-level LDPC curves or EESM/MIESM calibration.
- **Downlink only**; no uplink, SRS, or UL control.
- **CQI** is a per-subband value with a fixed delay, not the 38.214 differential subband
  format; no PMI/RI; no CQI measurement error beyond quantisation and staleness.
- **Interference** assumes neighbours are always fully loaded (cells run independently, on
  separate threads); no wrap-around, so sites at the edge of the 3-site cluster see less
  interference than in a large network.
- **Fading** is an AR(1) approximation of Jakes per tap, updated every slot at 30/120 km/h
  and every 8 slots at 3 km/h.
- **No RLC/PDCP**: bits lost after the 4th HARQ attempt are counted, not retransmitted;
  voice packets are late only if they wait in the buffer past the budget (HARQ delay after
  dequeue is not added).
- **Timing** is measured on a laptop CPU under WSL2, not a real-time OS; tails include OS
  noise. The scheduler runs single-threaded per cell.
