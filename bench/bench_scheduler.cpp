// Google Benchmark: one scheduler call per iteration on a 273-PRB cell (18 RBGs),
// 16 DCIs per slot, at 50 / 200 / 500 UEs.
#include <benchmark/benchmark.h>

#include "nrsim/synthetic.hpp"

namespace {

void run(benchmark::State& state, const char* name) {
    const int n = int(state.range(0));
    nrsim::SyntheticCell cell(n, 7, 16, 0.8);
    auto sched = nrsim::make_scheduler(name, n);
    nrsim::SchedOutput out;
    for (int i = 0; i < 200; ++i) {  // warm up EWMA state
        sched->schedule(cell.input(), out);
        cell.advance(out);
    }
    for (auto _ : state) {
        sched->schedule(cell.input(), out);
        benchmark::DoNotOptimize(out);
        state.PauseTiming();
        cell.advance(out);
        state.ResumeTiming();
    }
    state.SetLabel(name);
}

void BM_rr(benchmark::State& s) { run(s, "rr"); }
void BM_maxci(benchmark::State& s) { run(s, "maxci"); }
void BM_pf(benchmark::State& s) { run(s, "pf"); }
void BM_pf_scalar(benchmark::State& s) { run(s, "pf_scalar"); }
void BM_pf_naive(benchmark::State& s) { run(s, "pf_naive"); }
void BM_qos_pf(benchmark::State& s) { run(s, "qos_pf"); }

}  // namespace

BENCHMARK(BM_rr)->Arg(50)->Arg(200)->Arg(500)->Unit(benchmark::kMicrosecond);
BENCHMARK(BM_maxci)->Arg(50)->Arg(200)->Arg(500)->Unit(benchmark::kMicrosecond);
BENCHMARK(BM_pf)->Arg(50)->Arg(200)->Arg(500)->Unit(benchmark::kMicrosecond);
BENCHMARK(BM_pf_scalar)->Arg(50)->Arg(200)->Arg(500)->Unit(benchmark::kMicrosecond);
BENCHMARK(BM_pf_naive)->Arg(50)->Arg(200)->Arg(500)->Unit(benchmark::kMicrosecond);
BENCHMARK(BM_qos_pf)->Arg(50)->Arg(200)->Arg(500)->Unit(benchmark::kMicrosecond);

BENCHMARK_MAIN();
