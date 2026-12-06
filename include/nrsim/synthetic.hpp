#pragma once
// A synthetic, self-contained scheduler input (no channel/traffic simulation) for
// micro-benchmarks and scheduler unit tests. State evolves slot to slot: EWMA averages
// follow the allocations and a slice of UEs gets fresh subband CQI every slot.
#include <cstdint>
#include <vector>

#include "nrsim/rng.hpp"
#include "nrsim/scheduler.hpp"

namespace nrsim {

class SyntheticCell {
public:
    // full_buffer_frac: share of UEs with infinite data; the rest are voice-like
    // (small packets, head-of-line delay rising until served).
    SyntheticCell(int n_ue, uint64_t seed, int pdcch_max = 16, double full_buffer_frac = 1.0,
                  int n_prb = 273, int rbg_prb = 16);
    const SchedInput& input() const { return in_; }
    void advance(const SchedOutput& out);

    // Make every UE see the same flat channel (for fairness tests).
    void set_flat(float sinr_db);

private:
    void redraw(int u);
    int n_, npad_, nrbg_;
    Rng rng_;
    std::vector<uint16_t> rbg_prb_;
    std::vector<float> base_, olla_, avg_, hol_, gbr_, known_;
    std::vector<uint64_t> need_;
    std::vector<uint8_t> elig_, tclass_;
    std::vector<double> served_;
    uint64_t slot_ = 0;
    bool flat_ = false;
    SchedInput in_;
};

}  // namespace nrsim
