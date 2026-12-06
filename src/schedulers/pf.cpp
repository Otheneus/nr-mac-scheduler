// Proportional Fair: metric = estimated rate on the subband / EWMA throughput.
#include "metric_scheduler.hpp"

namespace nrsim::sched {

class PfScheduler final : public MetricScheduler {
public:
    PfScheduler(int max_ue, bool avx2) : MetricScheduler(max_ue, avx2) {}
    const char* name() const override { return avx2_ ? "pf" : "pf_scalar"; }

protected:
    void weights(const SchedInput& in) override {
        for (int u = 0; u < in.n_ue; ++u) w_[u] = usable(in, u) ? pf_weight(in, u) : 0.0f;
    }
};

std::unique_ptr<Scheduler> make_pf(int max_ue, bool avx2) {
    return std::make_unique<PfScheduler>(max_ue, avx2);
}

}  // namespace nrsim::sched
