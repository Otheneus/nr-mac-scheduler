#pragma once
// Link adaptation: CQI/MCS tables, TBS (38.214 5.1.3.2), BLER model, OLLA.
#include <cstdint>
#include <vector>

#include "nr_tables.hpp"
#include "nrsim/types.hpp"

namespace nrsim {

// TS 38.214 5.1.3.2 transport block size. r = code rate (R x 1024 / 1024).
uint32_t tbs_38214(int n_prb, int qm, double r, int n_symb_sh, int n_dmrs_prb, int n_oh,
                   int layers);

// SINR (dB) where a code with spectral efficiency `se` reaches 10% BLER.
// Attenuated Shannon: se = 0.8 * log2(1 + sinr / 1.25).
double thr10_db(double se);

// Everything the scheduler needs for one MCS/CQI table pair, precomputed.
struct LinkTables {
    static constexpr float kLutMinDb = -15.0f;
    static constexpr float kLutStepDb = 0.05f;
    static constexpr float kLutInvStep = 20.0f;
    static constexpr int kLutSize = 1201;  // -15 dB .. +45 dB

    int table = 2;
    int num_mcs = 0;
    int max_mcs = 0;
    uint8_t mcs_qm[32]{};
    double mcs_r[32]{};
    float mcs_se[32]{};
    float mcs_thr10_db[32]{};
    float cqi_se[16]{};
    float cqi_thr10_db[16]{};

    // Estimated SINR (dB, after OLLA) -> spectral efficiency / MCS of the best MCS that
    // meets the BLER target. Quantised at 0.05 dB so the AVX2 kernel can gather from it.
    alignas(64) float se_lut[kLutSize]{};
    uint8_t mcs_lut[kLutSize]{};
    uint8_t limited_lut[kLutSize]{};  // 1 = MCS pinned at table edge (OLLA has no room)
    float cap_lut[kLutSize]{};        // log2(1 + sinr) at the grid point

    std::vector<uint32_t> tbs_cache;  // [mcs * (kMaxPrb + 1) + n_prb]

    static int lut_index(float db) {
        float t = (db - kLutMinDb) * kLutInvStep;
        t = t < 0.0f ? 0.0f : t;
        t = t > float(kLutSize - 1) ? float(kLutSize - 1) : t;
        return int(t);
    }
    uint32_t tbs(int mcs, int n_prb) const { return tbs_cache[size_t(mcs) * (kMaxPrb + 1) + n_prb]; }
    int cqi_from_sinr(float sinr_db) const;
    float sinr_from_cqi(int cqi) const;
};

const LinkTables& link_tables(int table);  // 1 or 2

// Sigmoid BLER-vs-SINR curve of one MCS, with a hard Shannon cut-off:
// if log2(1 + sinr) < SE the block can never decode.
double bler(const LinkTables& lt, int mcs, double sinr_lin, double slope_per_db);

// Outer-loop link adaptation: SINR offset driven by first-transmission ACK/NACK.
struct OllaParams {
    bool enabled = true;
    float step_down_db = 0.5f;
    float step_up_db = 0.5f * 0.1f / 0.9f;
    float min_db = -15.0f;
    float max_db = 15.0f;
    static OllaParams make(bool enabled, double target, double step_down) {
        OllaParams p;
        p.enabled = enabled;
        p.step_down_db = float(step_down);
        p.step_up_db = float(step_down * target / (1.0 - target));
        return p;
    }
    float update(float delta, bool ack) const {
        if (!enabled) return delta;
        delta += ack ? step_up_db : -step_down_db;
        return delta < min_db ? min_db : (delta > max_db ? max_db : delta);
    }
};

}  // namespace nrsim
