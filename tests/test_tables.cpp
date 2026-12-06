#include <gtest/gtest.h>

#include <cmath>

#include "nrsim/link_adaptation.hpp"

using namespace nrsim;

TEST(Tables, SizesAndEdges) {
    const auto& t1 = link_tables(1);
    const auto& t2 = link_tables(2);
    EXPECT_EQ(t1.num_mcs, 29);
    EXPECT_EQ(t2.num_mcs, 28);
    EXPECT_EQ(t2.mcs_qm[27], 8);
    EXPECT_NEAR(t2.mcs_se[27], 7.4063, 1e-4);
    EXPECT_NEAR(t1.mcs_se[28], 5.5547, 1e-4);
    EXPECT_NEAR(t2.cqi_se[15], 7.4063, 1e-4);
    EXPECT_NEAR(t1.cqi_se[1], 0.1523, 1e-4);
}

TEST(Tables, BlerIsTenPercentAtThreshold) {
    for (int tab : {1, 2}) {
        const auto& lt = link_tables(tab);
        for (int m = 0; m < lt.num_mcs; ++m) {
            const double lin = std::pow(10.0, lt.mcs_thr10_db[m] / 10.0);
            EXPECT_NEAR(bler(lt, m, lin, 3.0), 0.1, 1e-4) << "table " << tab << " mcs " << m;
        }
    }
}

TEST(Tables, BlerDecreasesWithSinrAndIncreasesWithMcs) {
    const auto& lt = link_tables(2);
    for (int m = 0; m < lt.num_mcs; ++m) {
        double prev = 1.0;
        for (double db = -10; db <= 35; db += 0.5) {
            const double b = bler(lt, m, std::pow(10.0, db / 10.0), 3.0);
            ASSERT_LE(b, prev + 1e-12);
            prev = b;
        }
    }
    const double lin = std::pow(10.0, 1.2);
    for (int m = 1; m < lt.num_mcs; ++m) EXPECT_GE(bler(lt, m, lin, 3.0), bler(lt, m - 1, lin, 3.0));
}

TEST(Tables, BlerIsOneBeyondShannon) {
    const auto& lt = link_tables(2);
    // MCS 27 needs 7.41 bit/RE; at 15 dB Shannon gives log2(1+31.6) = 5.03
    EXPECT_EQ(bler(lt, 27, std::pow(10.0, 1.5), 3.0), 1.0);
}

TEST(Tables, CqiRoundTripPicksMatchingMcs) {
    // gNB maps CQI back to its 10%-BLER SINR; the MCS LUT at that SINR must have at least
    // the CQI's spectral efficiency (CQI SE values are a subset of the MCS SE values).
    for (int tab : {1, 2}) {
        const auto& lt = link_tables(tab);
        for (int c = 1; c < 16; ++c) {
            const float db = lt.sinr_from_cqi(c) + 0.06f;  // one LUT step above
            EXPECT_EQ(lt.cqi_from_sinr(db), c);
            const int m = lt.mcs_lut[LinkTables::lut_index(db)];
            EXPECT_GE(lt.mcs_se[m] + 1e-4f, lt.cqi_se[c]) << "table " << tab << " cqi " << c;
        }
        EXPECT_EQ(lt.cqi_from_sinr(-30.0f), 0);
        EXPECT_EQ(lt.cqi_from_sinr(60.0f), 15);
    }
}

TEST(Tables, LutMonotonicAndLimitedAtEdges) {
    const auto& lt = link_tables(2);
    for (int i = 1; i < LinkTables::kLutSize; ++i) {
        ASSERT_GE(lt.se_lut[i], lt.se_lut[i - 1]);
        ASSERT_GE(lt.cap_lut[i], lt.cap_lut[i - 1]);
    }
    EXPECT_EQ(lt.limited_lut[0], 1);                       // below MCS 0
    EXPECT_EQ(lt.limited_lut[LinkTables::kLutSize - 1], 1);  // at max MCS
    EXPECT_EQ(lt.limited_lut[LinkTables::lut_index(10.0f)], 0);
}

TEST(Tables, OllaEquilibriumIsTarget) {
    const auto p = OllaParams::make(true, 0.1, 0.5);
    // 9 ACKs and 1 NACK must cancel out exactly at the 10% target
    float d = 0.0f;
    for (int i = 0; i < 9; ++i) d = p.update(d, true);
    d = p.update(d, false);
    EXPECT_NEAR(d, 0.0f, 1e-5f);
    const auto off = OllaParams::make(false, 0.1, 0.5);
    EXPECT_EQ(off.update(1.0f, false), 1.0f);
}
