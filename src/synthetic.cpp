#include "nrsim/synthetic.hpp"

#include <algorithm>

namespace nrsim {

SyntheticCell::SyntheticCell(int n_ue, uint64_t seed, int pdcch_max, double full_buffer_frac,
                             int n_prb, int rbg_prb)
    : n_(n_ue), npad_((n_ue + 7) / 8 * 8), nrbg_((n_prb + rbg_prb - 1) / rbg_prb), rng_(seed) {
    for (int g = 0; g < nrbg_; ++g) rbg_prb_.push_back(uint16_t(std::min(rbg_prb, n_prb - g * rbg_prb)));
    base_.assign(npad_, 0.0f);
    olla_.assign(npad_, 0.0f);
    avg_.assign(npad_, 1.0f);
    hol_.assign(npad_, 0.0f);
    gbr_.assign(npad_, 0.0f);
    known_.assign(size_t(nrbg_) * npad_, LinkTables::kLutMinDb);
    need_.assign(npad_, 0);
    elig_.assign(npad_, 0);
    tclass_.assign(npad_, 0);
    served_.assign(npad_, 0.0);
    for (int u = 0; u < n_; ++u) {
        base_[u] = float(-5.0 + 30.0 * rng_.uniform());
        olla_[u] = float(rng_.normal());
        const bool full = rng_.uniform() < full_buffer_frac;
        tclass_[u] = uint8_t(full ? TrafficClass::FullBuffer : TrafficClass::Voice);
        need_[u] = full ? (uint64_t(1) << 40) : 60;
        hol_[u] = full ? 0.0f : float(rng_.uniform() * 40.0);
        elig_[u] = 1;
        redraw(u);
    }
    in_.n_ue = n_;
    in_.n_pad = npad_;
    in_.n_rbg = nrbg_;
    in_.rbg_prb = rbg_prb_.data();
    in_.pdcch_max = pdcch_max;
    in_.olla_db = olla_.data();
    in_.avg_thr = avg_.data();
    in_.need_bytes = need_.data();
    in_.eligible = elig_.data();
    in_.tclass = tclass_.data();
    in_.hol_ms = hol_.data();
    in_.gbr_bits = gbr_.data();
    in_.known_db = known_.data();
    in_.lt = &link_tables(2);
}

void SyntheticCell::redraw(int u) {
    for (int g = 0; g < nrbg_; ++g)
        known_[size_t(g) * npad_ + u] = flat_ ? base_[u] : base_[u] + float(4.0 * rng_.normal());
}

void SyntheticCell::set_flat(float sinr_db) {
    flat_ = true;
    for (int u = 0; u < n_; ++u) {
        base_[u] = sinr_db;
        olla_[u] = 0.0f;
        redraw(u);
    }
}

void SyntheticCell::advance(const SchedOutput& out) {
    for (int i = 0; i < out.n; ++i) {
        const auto& a = out.a[i];
        served_[a.ue] += a.tbs;
        if (TrafficClass(tclass_[a.ue]) == TrafficClass::Voice) hol_[a.ue] = 0.0f;
    }
    for (int u = 0; u < n_; ++u) {
        avg_[u] = 0.99f * avg_[u] + 0.01f * float(served_[u]);
        served_[u] = 0.0;
        if (TrafficClass(tclass_[u]) == TrafficClass::Voice) hol_[u] += 0.5f;
    }
    // ~10% of UEs report new subband CQI each slot (5 ms period)
    if (!flat_)
        for (int j = 0; j < (n_ + 9) / 10; ++j) redraw(int(rng_.below(uint32_t(n_))));
    in_.slot = ++slot_;
}

}  // namespace nrsim
