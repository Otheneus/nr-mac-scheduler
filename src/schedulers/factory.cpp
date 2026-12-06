#include <stdexcept>

#include "common.hpp"

namespace nrsim {
namespace sched {
std::unique_ptr<Scheduler> make_rr(int max_ue);
std::unique_ptr<Scheduler> make_maxci(int max_ue);
std::unique_ptr<Scheduler> make_pf(int max_ue, bool avx2);
std::unique_ptr<Scheduler> make_qos_pf(int max_ue);
std::unique_ptr<Scheduler> make_pf_naive(int max_ue);
}  // namespace sched

std::vector<std::string> scheduler_names() {
    return {"rr", "maxci", "pf", "qos_pf", "pf_scalar", "pf_naive"};
}

std::unique_ptr<Scheduler> make_scheduler(const std::string& name, int max_ue) {
    if (name == "rr") return sched::make_rr(max_ue);
    if (name == "maxci") return sched::make_maxci(max_ue);
    if (name == "pf") return sched::make_pf(max_ue, true);
    if (name == "pf_scalar") return sched::make_pf(max_ue, false);
    if (name == "qos_pf") return sched::make_qos_pf(max_ue);
    if (name == "pf_naive") return sched::make_pf_naive(max_ue);
    throw std::runtime_error("unknown scheduler: " + name);
}

}  // namespace nrsim
