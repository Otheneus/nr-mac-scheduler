#include "common.hpp"

namespace nrsim::sched {

void finalize_new(const SchedInput& in, int u, uint32_t mask, Allocation& a) {
    double cap = 0.0;
    int nprb = 0;
    for (int r = 0; r < in.n_rbg; ++r) {
        if (!(mask >> r & 1u)) continue;
        const float db = in.known_db[size_t(r) * in.n_pad + u] + in.olla_db[u];
        cap += in.rbg_prb[r] * double(in.lt->cap_lut[LinkTables::lut_index(db)]);
        nprb += in.rbg_prb[r];
    }
    const double eff_lin = std::exp2(cap / nprb) - 1.0;
    const float eff_db = float(10.0 * std::log10(eff_lin > 1e-6 ? eff_lin : 1e-6));
    const int i = LinkTables::lut_index(eff_db);
    a.ue = uint16_t(u);
    a.pid = -1;
    a.mcs = in.lt->mcs_lut[i];
    a.la_limited = in.lt->limited_lut[i] != 0;
    a.n_prb = uint16_t(nprb);
    a.rbg_mask = mask;
    a.tbs = in.lt->tbs(a.mcs, nprb);
    a.retx = false;
}

void place_retx(const SchedInput& in, SchedOutput& out, uint32_t& free_mask, bool freq_selective,
                uint64_t* busy, uint64_t stamp) {
    for (int k = 0; k < in.n_retx && out.n < in.pdcch_max; ++k) {
        const RetxReq& r = in.retx[k];
        if (busy[r.ue] == stamp) continue;  // one PDSCH per UE per slot
        // Candidate RBGs in preference order.
        int order[kMaxRbg];
        int n = 0;
        for (int g = 0; g < in.n_rbg; ++g)
            if (free_mask >> g & 1u) order[n++] = g;
        if (freq_selective) {
            float se[kMaxRbg];
            for (int g = 0; g < in.n_rbg; ++g) se[g] = 0.0f;
            for (int j = 0; j < n; ++j) se[order[j]] = est_se(in, r.ue, order[j]);
            // insertion sort (stable, n <= 32, and std::stable_sort may allocate)
            for (int j = 1; j < n; ++j) {
                const int v = order[j];
                int m = j;
                while (m > 0 && se[order[m - 1]] < se[v]) {
                    order[m] = order[m - 1];
                    --m;
                }
                order[m] = v;
            }
        }
        uint32_t mask = 0;
        int prb = 0;
        for (int j = 0; j < n && prb < r.n_prb; ++j) {
            mask |= 1u << order[j];
            prb += in.rbg_prb[order[j]];
        }
        if (prb < r.n_prb) continue;  // not enough room this slot, stays pending
        free_mask &= ~mask;
        busy[r.ue] = stamp;
        Allocation& a = out.a[out.n++];
        a.ue = r.ue;
        a.pid = int8_t(r.pid);
        a.mcs = r.mcs;
        a.n_prb = uint16_t(prb);
        a.rbg_mask = mask;
        a.tbs = 0;
        a.retx = true;
        a.la_limited = false;
    }
}

void alloc_freq_selective(const SchedInput& in, SchedOutput& out, const int* cand, int k,
                          const float* w, uint32_t& free_mask, PairScratch& ps) {
    // Same result as sorting all (candidate, RBG) pairs by (metric desc, k asc, rbg asc) and
    // taking them greedily (that is what pf_naive does), but without the sort: keep the best
    // still-hungry candidate per RBG and repeatedly take the best RBG. O(k * n_rbg).
    const int G = in.n_rbg;
    for (int c = 0; c < k; ++c) {
        const int u = cand[c];
        ps.got[c] = 0.0;
        ps.mask[c] = 0;
        ps.done[c] = false;
        for (int g = 0; g < G; ++g) ps.m[c][g] = est_se(in, u, g) * w[u];
    }
    auto best_for = [&](int g) {
        int bk = -1;
        float bm = 0.0f;
        for (int c = 0; c < k; ++c)
            if (!ps.done[c] && (bk < 0 || ps.m[c][g] > bm)) bm = ps.m[c][g], bk = c;
        ps.bk[g] = int8_t(bk);
        ps.bm[g] = bm;
    };
    for (int g = 0; g < G; ++g)
        if (free_mask >> g & 1u) best_for(g);
    while (free_mask) {
        int gs = -1;
        for (int g = 0; g < G; ++g) {
            if (!(free_mask >> g & 1u) || ps.bk[g] < 0) continue;
            if (gs < 0 || ps.bm[g] > ps.bm[gs] || (ps.bm[g] == ps.bm[gs] && ps.bk[g] < ps.bk[gs])) gs = g;
        }
        if (gs < 0) break;
        const int c = ps.bk[gs];
        const int u = cand[c];
        free_mask &= ~(1u << gs);
        ps.mask[c] |= 1u << gs;
        ps.got[c] += est_bits(in, u, gs);
        if (ps.got[c] >= double(in.need_bytes[u]) * 8.0) {
            ps.done[c] = true;
            for (int g = 0; g < G; ++g)
                if ((free_mask >> g & 1u) && ps.bk[g] == c) best_for(g);
        }
    }
    for (int c = 0; c < k && out.n < kMaxAllocPerSlot; ++c)
        if (ps.mask[c]) finalize_new(in, cand[c], ps.mask[c], out.a[out.n++]);
}

}  // namespace nrsim::sched
