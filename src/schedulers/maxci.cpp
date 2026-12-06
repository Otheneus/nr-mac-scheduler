// Max-C/I: always the best estimated rate per subband. Highest cell throughput,
// cell-edge users starve.
#include "metric_scheduler.hpp"

namespace nrsim::sched {

class MaxCiScheduler final : public MetricScheduler {
public:
    explicit MaxCiScheduler(int max_ue) : MetricScheduler(max_ue, true) {}
    const char* name() const override { return "maxci"; }

protected:
    void weights(const SchedInput& in) override {
        for (int u = 0; u < in.n_ue; ++u) w_[u] = usable(in, u) ? 1.0f : 0.0f;
    }
};

std::unique_ptr<Scheduler> make_maxci(int max_ue) { return std::make_unique<MaxCiScheduler>(max_ue); }

}  // namespace nrsim::sched
