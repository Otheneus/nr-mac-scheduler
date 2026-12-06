// Deliberately naive Proportional Fair, the "before" of the optimisation table.
// Same decisions as `pf` (tested bit-for-bit), written the obvious way:
//   - a heap-allocated object per user every slot, with its own std::vector of rates
//   - array-of-structs access, scalar loop, no SIMD
//   - full std::sort of all users, then of all (user, RBG) pairs in a std::vector
#include <memory>

#include "common.hpp"

namespace nrsim::sched {

class NaivePfScheduler final : public Scheduler {
public:
    explicit NaivePfScheduler(int max_ue) : busy_(size_t(max_ue), 0) {}
    const char* name() const override { return "pf_naive"; }

    struct User {
        int id = 0;
        bool usable = false;
        float weight = 0.0f;
        std::vector<float> sb_metric;
        float best = 0.0f;
        double need_bits = 0.0;
        double got_bits = 0.0;
        uint32_t mask = 0;
    };

    void schedule(const SchedInput& in, SchedOutput& out) override {
        out.n = 0;
        ++stamp_;
        uint32_t free = in.n_rbg >= 32 ? ~0u : (1u << in.n_rbg) - 1u;
        place_retx(in, out, free, true, busy_.data(), stamp_);
        if (!free || out.n >= in.pdcch_max) return;

        std::vector<std::unique_ptr<User>> users;
        for (int u = 0; u < in.n_ue; ++u) {
            auto obj = std::make_unique<User>();
            obj->id = u;
            obj->usable = in.eligible[u] && busy_[u] != stamp_;
            obj->weight = obj->usable ? pf_weight(in, u) : 0.0f;
            obj->need_bits = double(in.need_bytes[u]) * 8.0;
            for (int sb = 0; sb < in.n_rbg; ++sb) {
                const float se = est_se(in, u, sb);
                obj->sb_metric.push_back(se * obj->weight);
                if (se * obj->weight > obj->best) obj->best = se * obj->weight;
            }
            users.push_back(std::move(obj));
        }
        std::sort(users.begin(), users.end(), [](const auto& a, const auto& b) {
            return a->best > b->best || (a->best == b->best && a->id < b->id);
        });

        std::vector<User*> chosen;
        for (auto& p : users) {
            if (int(chosen.size()) >= in.pdcch_max - out.n) break;
            if (p->best > 0.0f) chosen.push_back(p.get());
        }

        std::vector<PairScratch::Pair> pairs;
        for (size_t c = 0; c < chosen.size(); ++c)
            for (int g = 0; g < in.n_rbg; ++g)
                if (free >> g & 1u) pairs.push_back({chosen[c]->sb_metric[g], uint16_t(c), uint8_t(g)});
        std::sort(pairs.begin(), pairs.end(), pair_before);
        for (const auto& p : pairs) {
            if (!(free >> p.rbg & 1u)) continue;
            User* usr = chosen[p.k];
            if (usr->got_bits >= usr->need_bits) continue;
            free &= ~(1u << p.rbg);
            usr->mask |= 1u << p.rbg;
            usr->got_bits += est_bits(in, usr->id, p.rbg);
        }
        for (User* usr : chosen)
            if (usr->mask) finalize_new(in, usr->id, usr->mask, out.a[out.n++]);
    }

private:
    std::vector<uint64_t> busy_;
    uint64_t stamp_ = 0;
};

std::unique_ptr<Scheduler> make_pf_naive(int max_ue) { return std::make_unique<NaivePfScheduler>(max_ue); }

}  // namespace nrsim::sched
