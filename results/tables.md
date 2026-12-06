### Mixed traffic: 3 cells x 200 UEs, 10 s (5th pct and Jain over full-buffer UEs)

| Scheduler | Cell throughput (Mbps) | 5th-pct user throughput (Mbps) | Jain's fairness | Voice packets late (%) | Video users at GBR (%) | First-tx BLER | p99 scheduling time (us) |
|---|---:|---:|---:|---:|---:|---:|---:|
| Round-robin | 117.5 | 0.133 | 0.612 | 0.00 | 3 | 0.139 | 4.1 |
| Max-C/I | 485.2 | 0.000 | 0.053 | 83.58 | 0 | 0.081 | 23.1 |
| PF | 173.7 | 0.168 | 0.670 | 0.00 | 10 | 0.114 | 24.1 |
| QoS-aware PF | 99.0 | 0.030 | 0.516 | 0.00 | 83 | 0.139 | 28.7 |

### Full buffer: 3 cells x 50 UEs, 10 s

| Scheduler | Cell throughput (Mbps) | 5th-pct user throughput (Mbps) | Jain's fairness | Voice packets late (%) | Video users at GBR (%) | First-tx BLER | p99 scheduling time (us) |
|---|---:|---:|---:|---:|---:|---:|---:|
| Round-robin | 133.8 | 0.292 | 0.568 | - | - | 0.131 | 2.6 |
| Max-C/I | 474.6 | 0.000 | 0.077 | - | - | 0.100 | 9.5 |
| PF | 201.7 | 0.346 | 0.640 | - | - | 0.104 | 16.5 |
| QoS-aware PF | 201.7 | 0.346 | 0.640 | - | - | 0.104 | 18.0 |

### Optimisation: PF scheduling time per slot, 273 PRBs / 18 RBGs, 16 DCIs (synthetic, 20k calls, median of 3 runs)

| UEs | naive p50 / p99 (us) | SoA scalar p50 / p99 | SoA + AVX2 p50 / p99 | speed-up p50 | speed-up p99 |
|---:|---:|---:|---:|---:|---:|
| 50 | 35.3 / 119.6 | 7.2 / 17.2 | 6.0 / 14.8 | 5.8x | 8.1x |
| 200 | 90.6 / 224.8 | 13.0 / 29.4 | 9.3 / 25.1 | 9.7x | 9.0x |
| 500 | 201.0 / 420.8 | 26.4 / 83.6 | 15.6 / 47.0 | 12.9x | 9.0x |

### In-simulator scheduling time (1 cell, mixed traffic, 5 s = 10k slots)

| Scheduler | 50 UEs p50 / p99 (us) | 200 UEs p50 / p99 | 500 UEs p50 / p99 |
|---|---:|---:|---:|
| Round-robin | 1.3 / 3.7 | 1.6 / 5.6 | 1.7 / 6.2 |
| Max-C/I | 4.4 / 12.2 | 8.2 / 27.2 | 15.5 / 55.2 |
| PF | 5.8 / 18.8 | 9.5 / 31.1 | 16.7 / 50.7 |
| QoS-aware PF | 6.0 / 19.1 | 10.8 / 35.3 | 20.6 / 62.0 |
| PF (SoA, scalar) | 7.0 / 23.2 | 14.1 / 50.1 | 28.1 / 79.2 |
| PF (naive) | 33.8 / 127.5 | 89.9 / 227.1 | 197.1 / 450.1 |

### Speed and CQI staleness (PF, full buffer, 3 cells x 30 UEs)

| Speed | CQI delay | OLLA | Cell throughput (Mbps) | First-tx BLER | Residual BLER |
|---:|---:|---|---:|---:|---:|
| 3 km/h | 2 ms | on | 227.3 | 0.105 | 0.0029 |
| 3 km/h | 2 ms | off | 229.4 | 0.025 | 0.0025 |
| 3 km/h | 8 ms | on | 219.7 | 0.107 | 0.0029 |
| 3 km/h | 8 ms | off | 221.6 | 0.062 | 0.0026 |
| 30 km/h | 2 ms | on | 193.4 | 0.111 | 0.0052 |
| 30 km/h | 2 ms | off | 191.3 | 0.273 | 0.0075 |
| 30 km/h | 8 ms | on | 150.9 | 0.114 | 0.0062 |
| 30 km/h | 8 ms | off | 140.5 | 0.473 | 0.0368 |
| 120 km/h | 2 ms | on | 104.7 | 0.110 | 0.0042 |
| 120 km/h | 2 ms | off | 99.0 | 0.729 | 0.0879 |
| 120 km/h | 8 ms | on | 104.5 | 0.109 | 0.0042 |
| 120 km/h | 8 ms | off | 97.8 | 0.731 | 0.0896 |
