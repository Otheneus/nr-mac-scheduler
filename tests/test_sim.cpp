// End-to-end properties of the simulator.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "nrsim/scheduler.hpp"
#include "nrsim/sim.hpp"

using namespace nrsim;

namespace {

Config small_mixed() {
    Config c;
    c.cells = 2;
    c.ues_per_cell = 40;
    c.duration_s = 1.5;
    c.speeds_kmh = {3, 30, 120};
    c.mix_voice = 0.3;
    c.mix_video = 0.1;
    c.mix_ftp = 0.3;
    c.mix_full_buffer = 0.3;
    c.ftp_rate_hz = 2.0;
    c.ftp_mean_file_mb = 0.2;
    c.pdcch_max_ue = 8;
    return c;
}

void expect_same(const SimResult& a, const SimResult& b) {
    // Everything except wall-clock timings must match bit for bit.
    EXPECT_EQ(a.c.delivered_bytes, b.c.delivered_bytes);
    EXPECT_EQ(a.c.arrived_bytes, b.c.arrived_bytes);
    EXPECT_EQ(a.c.first_tx, b.c.first_tx);
    EXPECT_EQ(a.c.first_nack, b.c.first_nack);
    EXPECT_EQ(a.c.retx_tx, b.c.retx_tx);
    EXPECT_EQ(a.c.harq_fail, b.c.harq_fail);
    EXPECT_EQ(a.c.voice_late_pkts, b.c.voice_late_pkts);
    EXPECT_EQ(a.c.rbg_used, b.c.rbg_used);
    EXPECT_EQ(a.c.shannon_bits, b.c.shannon_bits);
    ASSERT_EQ(a.ues.size(), b.ues.size());
    for (size_t i = 0; i < a.ues.size(); ++i) {
        EXPECT_EQ(a.ues[i].delivered_bytes, b.ues[i].delivered_bytes);
        EXPECT_EQ(a.ues[i].geometry_db, b.ues[i].geometry_db);
    }
    EXPECT_EQ(a.win_nack, b.win_nack);
}

double thr_mbps(const SimResult& r, const UeStats& u) {
    return double(u.delivered_bytes) * 8.0 / r.cfg.duration_s / 1e6;
}

}  // namespace

TEST(Sim, DeterministicForSameSeed) {
    const Config c = small_mixed();
    for (const char* s : {"pf", "qos_pf"}) {
        const SimResult a = run_simulation(c, s, 77);
        const SimResult b = run_simulation(c, s, 77);
        expect_same(a, b);
    }
    const SimResult x = run_simulation(c, "pf", 77);
    const SimResult y = run_simulation(c, "pf", 78);
    EXPECT_NE(x.c.delivered_bytes, y.c.delivered_bytes);
}

TEST(Sim, ThreadedAndSerialAgree) {
    Config c = small_mixed();
    c.threads = 1;
    const SimResult a = run_simulation(c, "pf", 5);
    c.threads = 2;
    const SimResult b = run_simulation(c, "pf", 5);
    expect_same(a, b);
}

TEST(Sim, OptimisedAndNaivePfGiveIdenticalResults) {
    const Config c = small_mixed();
    expect_same(run_simulation(c, "pf", 9), run_simulation(c, "pf_naive", 9));
    expect_same(run_simulation(c, "pf", 9), run_simulation(c, "pf_scalar", 9));
}

TEST(Sim, ByteConservationAndHarqBookkeeping) {
    const Config c = small_mixed();
    for (const auto& s : scheduler_names()) {
        const SimResult r = run_simulation(c, s, 11);
        const Counters& k = r.c;
        // every byte is delivered, lost, dropped or still queued, never counted twice
        EXPECT_EQ(k.arrived_bytes, k.delivered_bytes + k.harq_lost_bytes + k.dropped_late_bytes +
                                       k.dropped_overflow_bytes + k.in_buffer_bytes + k.in_harq_bytes)
            << s;
        // every TB ends in exactly one state
        EXPECT_EQ(k.tb_new, k.tb_ok + k.harq_fail + k.tb_open_end) << s;
        // every NACK below max_tx produced a retransmission (or one is still queued)
        EXPECT_EQ(k.nack_retx, k.retx_tx + k.retx_pending_end) << s;
        // TB attempts: first + retx = ACKs + NACKs seen + in flight
        EXPECT_LE(k.retx_tx, k.tb_new * uint64_t(c.harq_max_tx - 1)) << s;
        uint64_t per_ue = 0;
        for (const auto& u : r.ues) per_ue += u.delivered_bytes;
        EXPECT_EQ(per_ue, k.delivered_bytes) << s;
    }
}

TEST(Sim, NeverExceedsShannon) {
    Config c = small_mixed();
    c.mix_voice = c.mix_video = c.mix_ftp = 0;
    c.mix_full_buffer = 1;
    for (const char* s : {"maxci", "pf", "rr"}) {
        const SimResult r = run_simulation(c, s, 3);
        EXPECT_EQ(r.c.shannon_violations, 0u) << s;
        EXPECT_LT(double(r.c.delivered_bytes) * 8.0, r.c.shannon_bits) << s;
    }
}

TEST(Sim, OllaConvergesToTenPercentBler) {
    Config c;
    c.cells = 3;
    c.ues_per_cell = 30;
    c.duration_s = 6.0;
    c.speeds_kmh = {3, 30};
    c.pdcch_max_ue = 8;
    const SimResult r = run_simulation(c, "pf", 21);
    // Measured on first transmissions OLLA can steer (MCS not pinned at a table edge).
    ASSERT_GT(r.c.olla_tx, 20000u);
    const double bler = double(r.c.olla_nack) / double(r.c.olla_tx);
    EXPECT_NEAR(bler, 0.10, 0.01);
    // Without OLLA the stale CQI and the subband selection bias miss the target.
    c.olla = false;
    const SimResult n = run_simulation(c, "pf", 21);
    EXPECT_GT(std::fabs(double(n.c.olla_nack) / double(n.c.olla_tx) - 0.10), 0.02);
}

TEST(Sim, PfMatchesRoundRobinOnEqualChannels) {
    Config c;
    c.cells = 1;
    c.ues_per_cell = 16;
    c.duration_s = 3.0;
    c.fixed_sinr_db = 15.0;
    c.fading = false;
    c.pdcch_max_ue = 4;
    const SimResult pf = run_simulation(c, "pf", 4);
    const SimResult rr = run_simulation(c, "rr", 4);
    std::vector<double> a, b;
    for (const auto& u : pf.ues) a.push_back(thr_mbps(pf, u));
    for (const auto& u : rr.ues) b.push_back(thr_mbps(rr, u));
    EXPECT_GT(jain_index(a), 0.999);
    EXPECT_GT(jain_index(b), 0.999);
    const double ca = double(pf.c.delivered_bytes), cb = double(rr.c.delivered_bytes);
    EXPECT_NEAR(ca / cb, 1.0, 0.03);
}

TEST(Sim, MaxCiBeatsPfOnThroughputPfBeatsMaxCiOnFairness) {
    Config c = small_mixed();
    c.mix_voice = c.mix_video = c.mix_ftp = 0;
    c.mix_full_buffer = 1;
    c.duration_s = 2.0;
    const SimResult mx = run_simulation(c, "maxci", 2);
    const SimResult pf = run_simulation(c, "pf", 2);
    const SimResult rr = run_simulation(c, "rr", 2);
    auto jain = [](const SimResult& r) {
        std::vector<double> t;
        for (const auto& u : r.ues) t.push_back(double(u.delivered_bytes));
        return jain_index(t);
    };
    EXPECT_GT(mx.c.delivered_bytes, pf.c.delivered_bytes);
    EXPECT_GT(pf.c.delivered_bytes, rr.c.delivered_bytes);
    EXPECT_GT(jain(pf), jain(mx));
}

TEST(Sim, LateVoiceIsDroppedAndCounted) {
    Config c;
    c.cells = 1;
    c.ues_per_cell = 60;
    c.duration_s = 2.0;
    c.mix_voice = 0.5;
    c.mix_full_buffer = 0.5;
    const SimResult mx = run_simulation(c, "maxci", 8);  // starves weak voice users
    EXPECT_GT(mx.c.voice_late_pkts, 0u);
    EXPECT_GT(mx.c.dropped_late_bytes, 0u);
    EXPECT_LE(mx.c.dropped_late_bytes, mx.c.voice_late_pkts * uint64_t(c.voice_packet_bytes));
    const SimResult q = run_simulation(c, "qos_pf", 8);
    EXPECT_LT(q.c.voice_late_pkts, mx.c.voice_late_pkts);
}
