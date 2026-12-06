#include "nrsim/link_adaptation.hpp"

#include <cmath>

namespace nrsim {

double thr10_db(double se) { return 10.0 * std::log10(1.25 * (std::exp2(se / 0.8) - 1.0)); }

namespace {

LinkTables build(int table) {
    LinkTables t;
    t.table = table;
    auto fill_mcs = [&t](const auto& arr) {
        t.num_mcs = int(arr.size());
        for (int i = 0; i < t.num_mcs; ++i) {
            t.mcs_qm[i] = arr[i].qm;
            t.mcs_r[i] = arr[i].r1024 / 1024.0;
            t.mcs_se[i] = float(arr[i].se);
            t.mcs_thr10_db[i] = float(thr10_db(arr[i].se));
        }
    };
    auto fill_cqi = [&t](const auto& arr) {
        for (int i = 1; i < 16; ++i) {
            t.cqi_se[i] = float(arr[i].se);
            t.cqi_thr10_db[i] = float(thr10_db(arr[i].se));
        }
        t.cqi_se[0] = 0.0f;
        t.cqi_thr10_db[0] = t.cqi_thr10_db[1] - 3.0f;
    };
    if (table == 1) {
        fill_mcs(tables::kMcsTable1);
        fill_cqi(tables::kCqiTable1);
    } else {
        fill_mcs(tables::kMcsTable2);
        fill_cqi(tables::kCqiTable2);
    }
    t.max_mcs = t.num_mcs - 1;

    for (int i = 0; i < LinkTables::kLutSize; ++i) {
        const float db = LinkTables::kLutMinDb + float(i) * LinkTables::kLutStepDb;
        int mcs = -1;
        for (int m = 0; m < t.num_mcs; ++m)
            if (t.mcs_thr10_db[m] <= db) mcs = m;
        const bool limited = mcs < 0 || mcs == t.max_mcs;
        if (mcs < 0) mcs = 0;
        t.mcs_lut[i] = uint8_t(mcs);
        t.se_lut[i] = t.mcs_se[mcs];
        t.limited_lut[i] = limited ? 1 : 0;
        t.cap_lut[i] = float(std::log2(1.0 + std::pow(10.0, double(db) / 10.0)));
    }

    t.tbs_cache.assign(size_t(t.num_mcs) * (kMaxPrb + 1), 0);
    for (int m = 0; m < t.num_mcs; ++m)
        for (int n = 1; n <= kMaxPrb; ++n)
            t.tbs_cache[size_t(m) * (kMaxPrb + 1) + n] =
                tbs_38214(n, t.mcs_qm[m], t.mcs_r[m], kPdschSymbols, kDmrsRePerPrb, 0, 1);
    return t;
}

}  // namespace

const LinkTables& link_tables(int table) {
    static const LinkTables t1 = build(1);
    static const LinkTables t2 = build(2);
    return table == 1 ? t1 : t2;
}

int LinkTables::cqi_from_sinr(float sinr_db) const {
    int c = 0;
    for (int i = 1; i < 16; ++i)
        if (cqi_thr10_db[i] <= sinr_db) c = i;
    return c;
}

float LinkTables::sinr_from_cqi(int cqi) const { return cqi_thr10_db[cqi < 0 ? 0 : (cqi > 15 ? 15 : cqi)]; }

double bler(const LinkTables& lt, int mcs, double sinr_lin, double slope) {
    const double se = lt.mcs_se[mcs];
    if (sinr_lin <= 0.0 || std::log2(1.0 + sinr_lin) < se) return 1.0;  // beyond Shannon
    const double db = 10.0 * std::log10(sinr_lin);
    const double thr50 = double(lt.mcs_thr10_db[mcs]) - std::log(9.0) / slope;
    return 1.0 / (1.0 + std::exp(slope * (db - thr50)));
}

}  // namespace nrsim
