#include <gtest/gtest.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>

#include "../src/schedulers/common.hpp"
#include "nrsim/scheduler.hpp"
#include "nrsim/synthetic.hpp"

using namespace nrsim;

// ---- allocation counting (global operator new) ----
namespace {
std::atomic<bool> g_count{false};
std::atomic<long> g_allocs{0};
}  // namespace

void* operator new(std::size_t n) {
    if (g_count.load(std::memory_order_relaxed)) g_allocs.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return operator new(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept {
    try {
        return operator new(n);
    } catch (...) {
        return nullptr;
    }
}
void* operator new[](std::size_t n, const std::nothrow_t& t) noexcept { return operator new(n, t); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, const std::nothrow_t&) noexcept { std::free(p); }
void operator delete[](void* p, const std::nothrow_t&) noexcept { std::free(p); }

namespace {

long allocs_during(const std::string& name, int n_ue, int slots) {
    SyntheticCell cell(n_ue, 3, 16, 0.7);
    auto s = make_scheduler(name, n_ue);
    SchedOutput out;
    for (int i = 0; i < 50; ++i) s->schedule(cell.input(), out), cell.advance(out);
    long total = 0;
    for (int i = 0; i < slots; ++i) {
        g_allocs = 0;
        g_count = true;
        s->schedule(cell.input(), out);
        g_count = false;
        total += g_allocs;
        cell.advance(out);
    }
    return total;
}

bool same(const SchedOutput& a, const SchedOutput& b) {
    if (a.n != b.n) return false;
    for (int i = 0; i < a.n; ++i) {
        const auto &x = a.a[i], &y = b.a[i];
        if (x.ue != y.ue || x.pid != y.pid || x.mcs != y.mcs || x.n_prb != y.n_prb || x.rbg_mask != y.rbg_mask ||
            x.tbs != y.tbs || x.retx != y.retx)
            return false;
    }
    return true;
}

}  // namespace

TEST(Schedulers, NoHeapAllocationInSlotLoop) {
    for (const char* name : {"rr", "maxci", "pf", "pf_scalar", "qos_pf"})
        EXPECT_EQ(allocs_during(name, 300, 500), 0) << name;
    EXPECT_GT(allocs_during("pf_naive", 300, 10), 0);  // the naive baseline does allocate
}

TEST(Schedulers, OptimisedScalarAndNaivePfAgreeBitForBit) {
    for (int n : {7, 64, 333}) {
        SyntheticCell a(n, 21, 16, 0.6), b(n, 21, 16, 0.6), c(n, 21, 16, 0.6);
        auto pf = make_scheduler("pf", n), sc = make_scheduler("pf_scalar", n), nv = make_scheduler("pf_naive", n);
        SchedOutput oa, ob, oc;
        for (int s = 0; s < 1500; ++s) {
            pf->schedule(a.input(), oa);
            sc->schedule(b.input(), ob);
            nv->schedule(c.input(), oc);
            ASSERT_TRUE(same(oa, ob)) << "pf vs pf_scalar, n=" << n << " slot " << s;
            ASSERT_TRUE(same(oa, oc)) << "pf vs pf_naive, n=" << n << " slot " << s;
            a.advance(oa);
            b.advance(ob);
            c.advance(oc);
        }
    }
}

TEST(Schedulers, Avx2KernelMatchesScalar) {
    if (!sched::cpu_has_avx2()) GTEST_SKIP() << "no AVX2";
    SyntheticCell cell(203, 5, 16, 1.0);
    std::vector<float> w(208), b1(208), b2(208);
    for (int u = 0; u < 203; ++u) w[u] = 1.0f / float(1 + u);
    sched::best_metric(cell.input(), w.data(), b1.data(), true);
    sched::best_metric(cell.input(), w.data(), b2.data(), false);
    EXPECT_EQ(0, std::memcmp(b1.data(), b2.data(), 203 * sizeof(float)));
}

TEST(Schedulers, PdcchLimitAndDisjointRbgs) {
    for (const auto& name : scheduler_names()) {
        SyntheticCell cell(200, 8, 6, 0.5);
        auto s = make_scheduler(name, 200);
        SchedOutput out;
        for (int slot = 0; slot < 300; ++slot) {
            s->schedule(cell.input(), out);
            ASSERT_LE(out.n, 6) << name;
            uint32_t used = 0;
            std::vector<int> seen;
            for (int i = 0; i < out.n; ++i) {
                ASSERT_EQ(used & out.a[i].rbg_mask, 0u) << name << ": RBG given twice";
                used |= out.a[i].rbg_mask;
                for (int u : seen) ASSERT_NE(u, out.a[i].ue) << name << ": UE scheduled twice";
                seen.push_back(out.a[i].ue);
                ASSERT_GT(out.a[i].tbs, 0u);
            }
            cell.advance(out);
        }
    }
}

// With identical flat channels and full buffers, PF (rate / average) serves users in
// exactly the round-robin order: every user equally often, one after the other.
TEST(Schedulers, PfEqualsRoundRobinOnEqualChannels) {
    const int n = 12;
    for (const char* name : {"pf", "rr"}) {
        SyntheticCell cell(n, 1, 1, 1.0);
        cell.set_flat(12.0f);
        auto s = make_scheduler(name, n);
        SchedOutput out;
        for (int i = 0; i < 20 * n; ++i) s->schedule(cell.input(), out), cell.advance(out);
        std::vector<int> count(n, 0);
        int prev = -1;
        for (int i = 0; i < 50 * n; ++i) {
            s->schedule(cell.input(), out);
            ASSERT_EQ(out.n, 1);
            const int u = out.a[0].ue;
            ++count[u];
            if (prev >= 0) EXPECT_NE(u, prev);
            prev = u;
            cell.advance(out);
        }
        for (int u = 0; u < n; ++u) EXPECT_EQ(count[u], 50) << name << " ue " << u;
    }
}

TEST(Schedulers, RetransmissionsGoFirst) {
    SyntheticCell cell(50, 4, 16, 1.0);
    SchedInput in = cell.input();
    RetxReq r[2] = {{7, 3, 10, 40}, {9, 1, 5, 16}};
    in.retx = r;
    in.n_retx = 2;
    for (const auto& name : scheduler_names()) {
        auto s = make_scheduler(name, 50);
        SchedOutput out;
        s->schedule(in, out);
        ASSERT_GE(out.n, 2) << name;
        EXPECT_TRUE(out.a[0].retx && out.a[0].ue == 7 && out.a[0].pid == 3 && out.a[0].n_prb >= 40) << name;
        EXPECT_TRUE(out.a[1].retx && out.a[1].ue == 9 && out.a[1].mcs == 5) << name;
        for (int i = 2; i < out.n; ++i) EXPECT_NE(out.a[i].ue, 7) << name;
    }
}

TEST(Schedulers, QosPfServesUrgentVoiceFirst) {
    SyntheticCell cell(100, 6, 4, 0.5);
    SchedInput in = cell.input();
    std::vector<float> hol(in.hol_ms, in.hol_ms + in.n_pad);
    int urgent = -1;
    for (int u = 0; u < in.n_ue; ++u)
        if (TrafficClass(in.tclass[u]) == TrafficClass::Voice) {
            hol[u] = urgent < 0 ? 90.0f : 1.0f;
            if (urgent < 0) urgent = u;
        }
    ASSERT_GE(urgent, 0);
    in.hol_ms = hol.data();
    auto s = make_scheduler("qos_pf", 100);
    SchedOutput out;
    s->schedule(in, out);
    ASSERT_GE(out.n, 1);
    EXPECT_EQ(out.a[0].ue, urgent);
    EXPECT_FALSE(out.a[0].retx);
}

TEST(Schedulers, MaxCiPicksBestChannel) {
    SyntheticCell cell(64, 2, 1, 1.0);
    const SchedInput& in = cell.input();
    auto s = make_scheduler("maxci", 64);
    SchedOutput out;
    s->schedule(in, out);
    ASSERT_EQ(out.n, 1);
    float best = 0;
    for (int u = 0; u < in.n_ue; ++u)
        for (int g = 0; g < in.n_rbg; ++g) best = std::max(best, sched::est_se(in, u, g));
    float got = 0;
    for (int g = 0; g < in.n_rbg; ++g) got = std::max(got, sched::est_se(in, out.a[0].ue, g));
    EXPECT_EQ(got, best);
}
