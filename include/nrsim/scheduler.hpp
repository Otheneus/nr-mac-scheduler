#pragma once
// Pluggable downlink MAC scheduler interface.
// Every slot the simulator fills a SchedInput (read-only views of struct-of-arrays UE
// state) and the scheduler writes up to pdcch_max allocations into a SchedOutput.
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "nrsim/link_adaptation.hpp"
#include "nrsim/types.hpp"

namespace nrsim {

struct RetxReq {
    uint16_t ue;
    uint8_t pid;
    uint8_t mcs;
    uint16_t n_prb;  // PRBs of the first transmission (retx needs at least this many)
};

struct Allocation {
    uint16_t ue = 0;
    int8_t pid = -1;          // HARQ process for retx; -1 = new data
    uint8_t mcs = 0;
    uint16_t n_prb = 0;
    uint32_t rbg_mask = 0;    // bit i = RBG i (RBG == CQI subband)
    uint32_t tbs = 0;         // bits; for retx the original TBS is kept by HARQ
    bool retx = false;
    bool la_limited = false;  // MCS pinned at a table edge
};

struct SchedInput {
    uint64_t slot = 0;
    int n_ue = 0;
    int n_pad = 0;                   // n_ue rounded up to a multiple of 8 (SIMD)
    int n_rbg = 0;
    const uint16_t* rbg_prb = nullptr;  // PRBs per RBG
    int pdcch_max = 16;

    // Per UE, layout [n_pad]
    const float* olla_db = nullptr;     // OLLA offset (dB)
    const float* avg_thr = nullptr;     // EWMA served bits per slot
    const uint64_t* need_bytes = nullptr;
    const uint8_t* eligible = nullptr;  // has data, free HARQ process, valid CQI
    const uint8_t* tclass = nullptr;    // TrafficClass
    const float* hol_ms = nullptr;      // head-of-line delay
    const float* gbr_bits = nullptr;    // guaranteed bits per slot (video)
    // Per subband per UE, layout [sb * n_pad + u]: SINR the gNB infers from the last CQI.
    const float* known_db = nullptr;

    float voice_budget_ms = 100.0f;
    float voice_urgent_frac = 0.5f;

    const RetxReq* retx = nullptr;      // pending retransmissions, oldest first
    int n_retx = 0;
    const LinkTables* lt = nullptr;
};

struct SchedOutput {
    int n = 0;
    std::array<Allocation, kMaxAllocPerSlot> a{};
};

class Scheduler {
public:
    virtual ~Scheduler() = default;
    virtual const char* name() const = 0;
    virtual void schedule(const SchedInput& in, SchedOutput& out) = 0;
};

// rr | maxci | pf | qos_pf | pf_scalar (SoA, no AVX2) | pf_naive (objects + full sort)
std::unique_ptr<Scheduler> make_scheduler(const std::string& name, int max_ue);
std::vector<std::string> scheduler_names();

}  // namespace nrsim
