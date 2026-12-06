// QoS-aware PF, in strict tiers:
//   1. HARQ retransmissions                         (base class)
//   2. voice close to its delay budget, most-delayed first, on its best subbands
//   3. PF for everyone else, weighted by QoS: voice first (x2000, rising with delay),
//      video below its GBR ahead of best effort (x1000 weight) if the GBR is admissible
//      (needs <= 20% of the carrier at the UE's current rate).
#include "metric_scheduler.hpp"

namespace nrsim::sched {

class QosPfScheduler final : public MetricScheduler {
public:
    explicit QosPfScheduler(int max_ue) : MetricScheduler(max_ue, true), urgent_(w_.size(), 0) {}
    const char* name() const override { return "qos_pf"; }

protected:
    void pre_allocate(const SchedInput& in, SchedOutput& out, uint32_t& free) override {
        const float limit = in.voice_urgent_frac * in.voice_budget_ms;
        int n = 0;
        for (int u = 0; u < in.n_ue; ++u)
            if (usable(in, u) && TrafficClass(in.tclass[u]) == TrafficClass::Voice &&
                in.hol_ms[u] >= limit)
                urgent_[n++] = u;
        const float* hol = in.hol_ms;
        std::sort(urgent_.begin(), urgent_.begin() + n,
                  [hol](int a, int b) { return hol[a] > hol[b] || (hol[a] == hol[b] && a < b); });
        for (int j = 0; j < n && free && out.n < in.pdcch_max; ++j) {
            const int u = urgent_[j];
            const double need = double(in.need_bytes[u]) * 8.0;
            double got = 0.0;
            uint32_t mask = 0;
            while (got < need && free) {
                int best = -1;
                float bse = -1.0f;
                for (int g = 0; g < in.n_rbg; ++g) {
                    if (!(free >> g & 1u)) continue;
                    const float se = est_se(in, u, g);
                    if (se > bse) bse = se, best = g;
                }
                free &= ~(1u << best);
                mask |= 1u << best;
                got += est_bits(in, u, best);
            }
            finalize_new(in, u, mask, out.a[out.n++]);
            busy_[u] = stamp_;
        }
    }

    void weights(const SchedInput& in) override {
        for (int u = 0; u < in.n_ue; ++u)
            w_[u] = usable(in, u) ? pf_weight(in, u) * qos_factor(in, u) : 0.0f;
    }

private:
    std::vector<int> urgent_;
};

std::unique_ptr<Scheduler> make_qos_pf(int max_ue) { return std::make_unique<QosPfScheduler>(max_ue); }

}  // namespace nrsim::sched
