// TBS determination, TS 38.214 5.1.3.2. Expected values worked by hand from the
// spec procedure (comments show the steps) plus the well-known peak values for
// 273 PRBs, 256QAM MCS 27: 319 784 bits (1 layer) and 1 277 992 bits (4 layers).
#include <gtest/gtest.h>

#include "nrsim/link_adaptation.hpp"

using nrsim::tbs_38214;

TEST(Tbs, SmallestBlock) {
    // N_RE = 132, N_info = 132 * 120/1024 * 2 = 30.9 -> n = 3 -> N'_info = 24 -> TBS 24
    EXPECT_EQ(tbs_38214(1, 2, 120.0 / 1024, 12, 12, 0, 1), 24u);
}

TEST(Tbs, TableLookupBranch) {
    // MCS table 1 idx 9 (QPSK, R=679), 10 PRB, 12 symbols, 12 DMRS RE:
    // N_RE = 1320, N_info = 1750.5, n = 4, N'_info = 16*floor(109.4) = 1744 -> 1800
    EXPECT_EQ(tbs_38214(10, 2, 679.0 / 1024, 12, 12, 0, 1), 1800u);
}

TEST(Tbs, LargeBranchHighRate) {
    // 64QAM R=567, 50 PRB: N_info = 21927, n = 9, N'_info = 512*round(42.78) = 22016,
    // C = ceil(22040/8424) = 3, TBS = 24*ceil(22040/24) - 24 = 22032
    EXPECT_EQ(tbs_38214(50, 6, 567.0 / 1024, 12, 12, 0, 1), 22032u);
}

TEST(Tbs, LargeBranchLowRate) {
    // QPSK R=120 (<= 1/4), 273 PRB: N_info = 8445.9, n = 8, N'_info = 256*33 = 8448,
    // C = ceil(8472/3816) = 3, TBS = 24*ceil(8472/24) - 24 = 8448
    EXPECT_EQ(tbs_38214(273, 2, 120.0 / 1024, 12, 12, 0, 1), 8448u);
}

TEST(Tbs, MidBranchSingleCodeBlock) {
    // 16QAM R=378, 8 PRB: N_info = 1056*0.369*4 = 1559.25 -> n = 4 -> 1552 -> table 1608
    EXPECT_EQ(tbs_38214(8, 4, 378.0 / 1024, 12, 12, 0, 1), 1608u);
    // 16QAM R=434, 20 PRB: N_info = 2640*0.4238*4 = 4475.6 (> 3824), n = 7,
    // N'_info = max(3840, 128*round(34.78)) = 4480, R > 1/4, <= 8424 -> 8*ceil(4504/8)-24 = 4480
    EXPECT_EQ(tbs_38214(20, 4, 434.0 / 1024, 12, 12, 0, 1), 4480u);
}

TEST(Tbs, PeakSingleLayer256Qam) {
    // N'_RE capped at 156 (14 symbols, 12 DMRS RE)
    EXPECT_EQ(tbs_38214(273, 8, 948.0 / 1024, 14, 12, 0, 1), 319784u);
}

TEST(Tbs, PeakFourLayers256Qam) { EXPECT_EQ(tbs_38214(273, 8, 948.0 / 1024, 14, 12, 0, 4), 1277992u); }

TEST(Tbs, NreCapAt156) {
    // 14 symbols, no DMRS -> 168 RE/PRB but capped at 156
    EXPECT_EQ(tbs_38214(10, 2, 120.0 / 1024, 14, 0, 0, 1), tbs_38214(10, 2, 120.0 / 1024, 13, 0, 0, 1));
}

TEST(Tbs, MonotonicInPrbAndMcs) {
    const auto& lt = nrsim::link_tables(2);
    for (int m = 0; m < lt.num_mcs; ++m)
        for (int n = 2; n <= nrsim::kMaxPrb; ++n) ASSERT_GE(lt.tbs(m, n), lt.tbs(m, n - 1)) << m << " " << n;
    for (int n = 1; n <= nrsim::kMaxPrb; n += 17)
        for (int m = 1; m < lt.num_mcs; ++m) ASSERT_GE(lt.tbs(m, n), lt.tbs(m - 1, n)) << m << " " << n;
}

TEST(Tbs, AllTbsAreByteAlignedAndBelowInfoBits) {
    const auto& lt = nrsim::link_tables(1);
    for (int m = 0; m < lt.num_mcs; ++m)
        for (int n = 1; n <= nrsim::kMaxPrb; ++n) {
            const uint32_t t = lt.tbs(m, n);
            ASSERT_EQ(t % 8, 0u);
            const double ninfo = double(nrsim::kRePerPrb) * n * lt.mcs_r[m] * lt.mcs_qm[m];
            ASSERT_LE(double(t), ninfo * 1.05 + 24.0);  // quantisation only rounds a little up
        }
}
