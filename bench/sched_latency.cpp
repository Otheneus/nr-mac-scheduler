// Per-call latency distribution (p50/p99/p99.9) of each scheduler vs number of UEs.
// Google Benchmark reports means; a real-time budget is about the tail, so this tool
// times every call and prints CSV:  scheduler,n_ue,calls,mean_us,p50_us,p99_us,p999_us,max_us
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "nrsim/synthetic.hpp"

int main(int argc, char** argv) {
    const int calls = argc > 1 ? std::atoi(argv[1]) : 20000;
    std::vector<std::string> scheds = {"rr", "maxci", "pf", "qos_pf", "pf_scalar", "pf_naive"};
    std::vector<int> sizes = {50, 100, 200, 300, 400, 500};
    if (argc > 2) scheds = {argv[2]};
    std::printf("scheduler,n_ue,calls,mean_us,p50_us,p99_us,p999_us,max_us\n");
    for (const auto& name : scheds) {
        for (int n : sizes) {
            nrsim::SyntheticCell cell(n, 11, 16, 0.8);
            auto sched = nrsim::make_scheduler(name, n);
            nrsim::SchedOutput out;
            for (int i = 0; i < 1000; ++i) {
                sched->schedule(cell.input(), out);
                cell.advance(out);
            }
            std::vector<double> t(static_cast<size_t>(calls), 0.0);
            for (int i = 0; i < calls; ++i) {
                const auto t0 = std::chrono::steady_clock::now();
                sched->schedule(cell.input(), out);
                const auto t1 = std::chrono::steady_clock::now();
                t[size_t(i)] = std::chrono::duration<double, std::micro>(t1 - t0).count();
                cell.advance(out);
            }
            double sum = 0;
            for (double x : t) sum += x;
            std::sort(t.begin(), t.end());
            auto q = [&](double p) { return t[std::min(t.size() - 1, size_t(p / 100.0 * double(t.size())))]; };
            std::printf("%s,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f\n", name.c_str(), n, calls, sum / double(calls), q(50),
                        q(99), q(99.9), t.back());
            std::fflush(stdout);
        }
    }
    return 0;
}
