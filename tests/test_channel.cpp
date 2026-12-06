#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "nrsim/channel.hpp"

using namespace nrsim;

TEST(Channel, UmaPathLossFormulas) {
    // TR 38.901 UMa LOS: 28 + 22 log10(d3D) + 20 log10(fc)
    EXPECT_NEAR(Channel::pathloss_uma_db(100.0, 3.5, 1.5, true), 28 + 44 + 20 * std::log10(3.5), 1e-9);
    // NLOS is max(LOS, NLOS'), and NLOS' grows faster with distance
    const double nlos = Channel::pathloss_uma_db(300.0, 3.5, 1.5, false);
    EXPECT_NEAR(nlos, 13.54 + 39.08 * std::log10(300.0) + 20 * std::log10(3.5), 1e-9);
    EXPECT_GE(nlos, Channel::pathloss_uma_db(300.0, 3.5, 1.5, true));
    EXPECT_DOUBLE_EQ(Channel::los_prob_uma(10.0), 1.0);
    EXPECT_LT(Channel::los_prob_uma(300.0), 0.1);
}

TEST(Channel, BesselJ0) {
    EXPECT_NEAR(Channel::bessel_j0(0.0), 1.0, 1e-15);
    EXPECT_NEAR(Channel::bessel_j0(2.404825557695773), 0.0, 1e-9);  // first zero
    EXPECT_NEAR(Channel::bessel_j0(1.0), 0.7651976865579666, 1e-12);
}

namespace {
Config flat_cfg(double speed) {
    Config c;
    c.cells = 1;
    c.fixed_sinr_db = 10.0;
    c.speeds_kmh = {speed};
    return c;
}
}  // namespace

TEST(Channel, FadingHasUnitMeanPower) {
    const Config c = flat_cfg(30.0);
    const int n = 50;
    Rng rng(5);
    Channel ch(c, 0, n, std::vector<float>(n, 30.0f), rng);
    double sum = 0;
    long cnt = 0;
    for (uint64_t s = 0; s < 4000; ++s) {
        ch.step(s, rng);
        if (s % 20) continue;
        for (int u = 0; u < n; ++u)
            for (int g = 0; g < ch.n_sb(); ++g) sum += ch.sinr(u)[g], ++cnt;
    }
    EXPECT_NEAR(sum / double(cnt) / 10.0, 1.0, 0.05);  // E|h|^2 = 1, geometry 10 dB
}

TEST(Channel, FasterUsersDecorrelateFaster) {
    auto mean_change = [](double speed) {
        const Config c = flat_cfg(speed);
        const int n = 40;
        Rng rng(9);
        Channel ch(c, 0, n, std::vector<float>(n, float(speed)), rng);
        std::vector<float> prev(size_t(n) * ch.n_sb());
        double acc = 0;
        long cnt = 0;
        for (uint64_t s = 0; s < 2000; ++s) {
            ch.step(s, rng);
            if (s % 10 == 0) {
                for (int u = 0; u < n; ++u)
                    for (int g = 0; g < ch.n_sb(); ++g) {
                        const float db = 10.0f * std::log10(ch.sinr(u)[g]);
                        if (s) acc += std::fabs(db - prev[size_t(u) * ch.n_sb() + g]), ++cnt;
                        prev[size_t(u) * ch.n_sb() + g] = db;
                    }
            }
        }
        return acc / double(cnt);
    };
    const double slow = mean_change(3.0), fast = mean_change(120.0);
    EXPECT_LT(slow, 1.5);   // dB change over 5 ms at 3 km/h: small
    EXPECT_GT(fast, 3.0);   // at 120 km/h: essentially a new channel
}

TEST(Channel, FrequencySelective) {
    const Config c = flat_cfg(3.0);
    Rng rng(3);
    Channel ch(c, 0, 20, std::vector<float>(20, 3.0f), rng);
    double spread = 0;
    for (int u = 0; u < 20; ++u) {
        float lo = 1e9f, hi = 0;
        for (int g = 0; g < ch.n_sb(); ++g) lo = std::min(lo, ch.sinr(u)[g]), hi = std::max(hi, ch.sinr(u)[g]);
        spread += 10.0 * std::log10(hi / lo);
    }
    EXPECT_GT(spread / 20.0, 5.0);  // > 5 dB between best and worst subband on average
}

TEST(Channel, GeometryWithinCap) {
    Config c;
    c.cells = 3;
    Rng rng(1);
    Channel ch(c, 1, 300, std::vector<float>(300, 3.0f), rng);
    for (int u = 0; u < 300; ++u) {
        EXPECT_LE(ch.geometry_db(u), c.max_sinr_db + 1e-3);
        EXPECT_GT(ch.geometry_db(u), -15.0);  // best-server association: no deep negative tail
        EXPECT_LE(ch.distance_m(u), c.isd_m / std::sqrt(3.0) + 1.0);
    }
}
