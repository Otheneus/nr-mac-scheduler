#pragma once
// Building blocks shared by all schedulers. None of them allocate.
#include <algorithm>
#include <cmath>
#include <vector>

#include "nrsim/scheduler.hpp"

namespace nrsim::sched {

inline float est_se(const SchedInput& in, int u, int sb) {
    return in.lt->se_lut[LinkTables::lut_index(in.known_db[size_t(sb) * in.n_pad + u] + in.olla_db[u])];
}

inline double est_bits(const SchedInput& in, int u, int rbg) {
    return double(est_se(in, u, rbg)) * kRePerPrb * in.rbg_prb[rbg];
}

inline float pf_weight(const SchedInput& in, int u) {
    const float avg = in.avg_thr[u] < 1e-3f ? 1e-3f : in.avg_thr[u];
    return 1.0f / avg;
}

// QoS factor for QoS-aware PF (non-urgent tier):
//  voice: 5QI 1 outranks everything else (x2000) and grows with head-of-line delay;
//         it needs a handful of PRBs, so strict priority costs almost nothing.
//  video: a GBR bearer below its guaranteed rate jumps ahead of best effort (x1000), but
//  only if its GBR is admissible, i.e. needs at most kGbrMaxShare of the carrier at the
//  UE's current wideband rate (simple admission control); otherwise it is plain PF.
inline constexpr double kGbrMaxShare = 0.2;
inline float qos_factor(const SchedInput& in, int u) {
    switch (TrafficClass(in.tclass[u])) {
        case TrafficClass::Voice: return 2000.0f * (1.0f + 3.0f * in.hol_ms[u] / in.voice_budget_ms);
        case TrafficClass::Video: {
            if (in.avg_thr[u] >= in.gbr_bits[u]) return 1.0f;
            double cell_bits = 0.0;  // bits/slot if the UE had the whole carrier
            for (int g = 0; g < in.n_rbg; ++g) cell_bits += est_bits(in, u, g);
            return double(in.gbr_bits[u]) <= kGbrMaxShare * cell_bits ? 1000.0f : 1.0f;
        }
        default: return 1.0f;
    }
}

// Pick the MCS from the capacity-averaged estimated SINR over the allocated RBGs, then TBS.
void finalize_new(const SchedInput& in, int u, uint32_t mask, Allocation& a);

// Place pending retransmissions first (they have priority). Marks those UEs busy
// (busy[u] == stamp) and removes used RBGs from free_mask.
void place_retx(const SchedInput& in, SchedOutput& out, uint32_t& free_mask, bool freq_selective,
                uint64_t* busy, uint64_t stamp);

// Frequency-selective greedy: (candidate, RBG) pairs taken best metric first
// (metric = est_se * w[u]); each RBG goes to the best pair whose UE still has data.
struct PairScratch {
    struct Pair {
        float m;
        uint16_t k;
        uint8_t rbg;
    };
    float m[kMaxAllocPerSlot][kMaxRbg]{};
    float bm[kMaxRbg]{};
    int8_t bk[kMaxRbg]{};
    bool done[kMaxAllocPerSlot]{};
    std::array<double, kMaxAllocPerSlot> got{};
    std::array<uint32_t, kMaxAllocPerSlot> mask{};
};

inline bool pair_before(const PairScratch::Pair& a, const PairScratch::Pair& b) {
    if (a.m != b.m) return a.m > b.m;
    if (a.k != b.k) return a.k < b.k;
    return a.rbg < b.rbg;
}

void alloc_freq_selective(const SchedInput& in, SchedOutput& out, const int* cand, int k,
                          const float* w, uint32_t& free_mask, PairScratch& ps);

// Best metric over subbands for every UE: best[u] = max_sb se_lut[idx(known + olla)] * w[u].
// AVX2 path processes 8 UEs per step with gathers; scalar path is bit-identical.
void best_metric(const SchedInput& in, const float* w, float* best, bool use_avx2);
bool cpu_has_avx2();

}  // namespace nrsim::sched
