#pragma once
// Base for metric-driven, frequency-selective schedulers (Max-C/I, PF, QoS-PF).
// Per slot:  retx first -> optional priority tier -> weights w[u] -> SIMD best metric
//            -> top-K by nth_element (PDCCH budget) -> greedy (UE, RBG) pairing.
// All scratch is sized in the constructor: the per-slot path never allocates.
#include "common.hpp"

namespace nrsim::sched {

class MetricScheduler : public Scheduler {
public:
    MetricScheduler(int max_ue, bool use_avx2)
        : avx2_(use_avx2),
          w_(size_t((max_ue + 7) / 8 * 8), 0.0f),
          best_(w_.size(), 0.0f),
          cand_(w_.size(), 0),
          busy_(w_.size(), 0) {}

    void schedule(const SchedInput& in, SchedOutput& out) final {
        out.n = 0;
        ++stamp_;
        uint32_t free = in.n_rbg >= 32 ? ~0u : (1u << in.n_rbg) - 1u;
        place_retx(in, out, free, true, busy_.data(), stamp_);
        pre_allocate(in, out, free);
        if (!free || out.n >= in.pdcch_max) return;

        weights(in);
        for (int u = in.n_ue; u < in.n_pad; ++u) w_[u] = 0.0f;
        best_metric(in, w_.data(), best_.data(), avx2_);

        int n = 0;
        for (int u = 0; u < in.n_ue; ++u)
            if (best_[u] > 0.0f) cand_[n++] = u;
        const int k = std::min(in.pdcch_max - out.n, n);
        if (k <= 0) return;
        const float* b = best_.data();
        auto cmp = [b](int x, int y) { return b[x] > b[y] || (b[x] == b[y] && x < y); };
        if (k < n) std::nth_element(cand_.begin(), cand_.begin() + k, cand_.begin() + n, cmp);
        std::sort(cand_.begin(), cand_.begin() + k, cmp);
        alloc_freq_selective(in, out, cand_.data(), k, w_.data(), free, ps_);
    }

protected:
    bool usable(const SchedInput& in, int u) const { return in.eligible[u] && busy_[u] != stamp_; }
    virtual void weights(const SchedInput& in) = 0;
    virtual void pre_allocate(const SchedInput&, SchedOutput&, uint32_t&) {}

    bool avx2_;
    std::vector<float> w_, best_;
    std::vector<int> cand_;
    std::vector<uint64_t> busy_;
    uint64_t stamp_ = 0;
    PairScratch ps_;
};

}  // namespace nrsim::sched
