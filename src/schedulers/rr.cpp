// Round-robin baseline: next K users with data (K = PDCCH budget), contiguous RBG
// chunks of equal size, no use of channel knowledge except for the MCS.
#include "common.hpp"

namespace nrsim::sched {

class RrScheduler final : public Scheduler {
public:
    explicit RrScheduler(int max_ue) : busy_(size_t(max_ue), 0) {}
    const char* name() const override { return "rr"; }

    void schedule(const SchedInput& in, SchedOutput& out) override {
        out.n = 0;
        ++stamp_;
        uint32_t free = in.n_rbg >= 32 ? ~0u : (1u << in.n_rbg) - 1u;
        place_retx(in, out, free, false, busy_.data(), stamp_);
        if (!free || out.n >= in.pdcch_max) return;

        int cand[kMaxAllocPerSlot];
        int k = 0;
        const int kmax = in.pdcch_max - out.n;
        int last = -1;
        for (int j = 0; j < in.n_ue && k < kmax; ++j) {
            const int u = int((next_ + j) % uint32_t(in.n_ue));
            if (in.eligible[u] && busy_[u] != stamp_) cand[k++] = last = u;
        }
        if (k == 0) return;
        next_ = uint32_t(last + 1) % uint32_t(in.n_ue);

        int rbgs[kMaxRbg];
        int nf = 0;
        for (int g = 0; g < in.n_rbg; ++g)
            if (free >> g & 1u) rbgs[nf++] = g;
        uint32_t mask[kMaxAllocPerSlot] = {};
        double got[kMaxAllocPerSlot] = {};
        int pos = 0;
        // Pass 1: equal share each; pass 2: leftovers to whoever still has data.
        for (int c = 0; c < k; ++c) {
            const int share = nf / k + (c < nf % k ? 1 : 0);
            const double need = double(in.need_bytes[cand[c]]) * 8.0;
            for (int s = 0; s < share && pos < nf && got[c] < need; ++s) {
                mask[c] |= 1u << rbgs[pos];
                got[c] += est_bits(in, cand[c], rbgs[pos]);
                ++pos;
            }
        }
        for (int c = 0; c < k && pos < nf; ++c) {
            const double need = double(in.need_bytes[cand[c]]) * 8.0;
            while (pos < nf && got[c] < need) {
                mask[c] |= 1u << rbgs[pos];
                got[c] += est_bits(in, cand[c], rbgs[pos]);
                ++pos;
            }
        }
        for (int c = 0; c < k; ++c)
            if (mask[c]) finalize_new(in, cand[c], mask[c], out.a[out.n++]);
    }

private:
    std::vector<uint64_t> busy_;
    uint64_t stamp_ = 0;
    uint32_t next_ = 0;
};

std::unique_ptr<Scheduler> make_rr(int max_ue) { return std::make_unique<RrScheduler>(max_ue); }

}  // namespace nrsim::sched
