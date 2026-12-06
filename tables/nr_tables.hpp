#pragma once
// 3GPP TS 38.214 tables used by the simulator, as constexpr arrays.
// Code rates are given as R x 1024 (the way the spec writes them).
#include <array>
#include <cstdint>

namespace nrsim::tables {

struct McsRow {
    uint8_t qm;     // modulation order (bits per symbol)
    double r1024;   // target code rate x 1024
    double se;      // spectral efficiency (bits per RE)
};

struct CqiRow {
    uint8_t qm;     // 0 = "out of range"
    double r1024;
    double se;
};

// TS 38.214 Table 5.1.3.1-1: MCS index table 1 for PDSCH (QPSK..64QAM).
// Indices 29..31 are reserved (retransmission only) and left out.
inline constexpr std::array<McsRow, 29> kMcsTable1{{
    {2, 120, 0.2344}, {2, 157, 0.3066}, {2, 193, 0.3770}, {2, 251, 0.4902},
    {2, 308, 0.6016}, {2, 379, 0.7402}, {2, 449, 0.8770}, {2, 526, 1.0273},
    {2, 602, 1.1758}, {2, 679, 1.3262}, {4, 340, 1.3281}, {4, 378, 1.4766},
    {4, 434, 1.6953}, {4, 490, 1.9141}, {4, 553, 2.1602}, {4, 616, 2.4063},
    {4, 658, 2.5703}, {6, 438, 2.5664}, {6, 466, 2.7305}, {6, 517, 3.0293},
    {6, 567, 3.3223}, {6, 616, 3.6094}, {6, 666, 3.9023}, {6, 719, 4.2129},
    {6, 772, 4.5234}, {6, 822, 4.8164}, {6, 873, 5.1152}, {6, 910, 5.3320},
    {6, 948, 5.5547},
}};

// TS 38.214 Table 5.1.3.1-2: MCS index table 2 for PDSCH (QPSK..256QAM).
// Indices 28..31 are reserved and left out.
inline constexpr std::array<McsRow, 28> kMcsTable2{{
    {2, 120, 0.2344}, {2, 193, 0.3770}, {2, 308, 0.6016}, {2, 449, 0.8770},
    {2, 602, 1.1758}, {4, 378, 1.4766}, {4, 434, 1.6953}, {4, 490, 1.9141},
    {4, 553, 2.1602}, {4, 616, 2.4063}, {4, 658, 2.5703}, {6, 466, 2.7305},
    {6, 517, 3.0293}, {6, 567, 3.3223}, {6, 616, 3.6094}, {6, 666, 3.9023},
    {6, 719, 4.2129}, {6, 772, 4.5234}, {6, 822, 4.8164}, {6, 873, 5.1152},
    {8, 682.5, 5.3320}, {8, 711, 5.5547}, {8, 754, 5.8906}, {8, 797, 6.2266},
    {8, 841, 6.5703}, {8, 885, 6.9141}, {8, 916.5, 7.1602}, {8, 948, 7.4063},
}};

// TS 38.214 Table 5.2.2.1-2: 4-bit CQI table 1 (up to 64QAM).
inline constexpr std::array<CqiRow, 16> kCqiTable1{{
    {0, 0, 0.0},      {2, 78, 0.1523},  {2, 120, 0.2344}, {2, 193, 0.3770},
    {2, 308, 0.6016}, {2, 449, 0.8770}, {2, 602, 1.1758}, {4, 378, 1.4766},
    {4, 490, 1.9141}, {4, 616, 2.4063}, {6, 466, 2.7305}, {6, 567, 3.3223},
    {6, 666, 3.9023}, {6, 772, 4.5234}, {6, 873, 5.1152}, {6, 948, 5.5547},
}};

// TS 38.214 Table 5.2.2.1-3: 4-bit CQI table 2 (up to 256QAM).
inline constexpr std::array<CqiRow, 16> kCqiTable2{{
    {0, 0, 0.0},      {2, 78, 0.1523},  {2, 193, 0.3770}, {2, 449, 0.8770},
    {4, 378, 1.4766}, {4, 490, 1.9141}, {4, 616, 2.4063}, {6, 466, 2.7305},
    {6, 567, 3.3223}, {6, 666, 3.9023}, {6, 772, 4.5234}, {6, 873, 5.1152},
    {8, 711, 5.5547}, {8, 797, 6.2266}, {8, 885, 6.9141}, {8, 948, 7.4063},
}};

// TS 38.214 Table 5.1.3.2-1: TBS for N_info <= 3824.
inline constexpr std::array<uint16_t, 93> kTbsTable{{
    24,   32,   40,   48,   56,   64,   72,   80,   88,   96,   104,  112,  120,  128,
    136,  144,  152,  160,  168,  176,  184,  192,  208,  224,  240,  256,  272,  288,
    304,  320,  336,  352,  368,  384,  408,  432,  456,  480,  504,  528,  552,  576,
    608,  640,  672,  704,  736,  768,  808,  848,  888,  928,  984,  1032, 1064, 1128,
    1160, 1192, 1224, 1256, 1288, 1320, 1352, 1416, 1480, 1544, 1608, 1672, 1736, 1800,
    1864, 1928, 2024, 2088, 2152, 2216, 2280, 2408, 2472, 2536, 2600, 2664, 2728, 2792,
    2856, 2976, 3104, 3240, 3368, 3496, 3624, 3752, 3824,
}};

constexpr bool tbs_table_sorted() {
    for (std::size_t i = 1; i < kTbsTable.size(); ++i)
        if (kTbsTable[i] <= kTbsTable[i - 1]) return false;
    return true;
}
static_assert(tbs_table_sorted(), "TBS table must be strictly increasing");

template <class Arr>
constexpr bool se_sorted(const Arr& a, std::size_t from) {
    for (std::size_t i = from + 1; i < a.size(); ++i)
        if (a[i].se < a[i - 1].se) return false;
    return true;
}
// Note: MCS table 1 is not strictly monotonic (MCS 16 -> 17 drops 2.5703 -> 2.5664).
static_assert(se_sorted(kMcsTable2, 0), "MCS table 2 SE must not decrease");
static_assert(se_sorted(kCqiTable1, 1) && se_sorted(kCqiTable2, 1), "CQI SE must increase");

}  // namespace nrsim::tables
