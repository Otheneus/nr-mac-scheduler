// Slot loop of one cell:
//   traffic -> voice deadline drops -> channel -> CQI measure/report -> HARQ feedback
//   -> scheduler (timed) -> PHY abstraction (BLER draw) -> PF averages -> KPIs
#include "nrsim/sim.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <exception>
#include <memory>
#include <thread>

#include "nrsim/channel.hpp"
#include "nrsim/harq.hpp"
#include "nrsim/link_adaptation.hpp"
#include "nrsim/rng.hpp"
#include "nrsim/scheduler.hpp"
#include "nrsim/traffic.hpp"

namespace nrsim {
namespace {

constexpr uint64_t kFullBufferNeed = uint64_t(1) << 40;

class CellSim {
public:
    CellSim(const Config& cfg, int cell, const std::string& sched_name, uint64_t seed)
        : cfg_(cfg),
          cell_(cell),
          n_(cfg.ues_per_cell),
          npad_((cfg.ues_per_cell + 7) / 8 * 8),
          nsb_(cfg.n_rbg()),
          lt_(link_tables(cfg.cqi_table)),
          rng_drop_(seed, uint64_t(cell), 0),
          rng_chan_(seed, uint64_t(cell), 1),
          rng_traf_(seed, uint64_t(cell), 2),
          rng_harq_(seed, uint64_t(cell), 3),
          olla_p_(OllaParams::make(cfg.olla, cfg.bler_target, cfg.olla_step_db)) {
        speed_.resize(n_);
        for (int u = 0; u < n_; ++u)
            speed_[u] = float(cfg.speeds_kmh[rng_drop_.below(uint32_t(cfg.speeds_kmh.size()))]);
        chan_ = std::make_unique<Channel>(cfg, cell, n_, speed_, rng_drop_);
        traffic_ = std::make_unique<TrafficGen>(cfg, n_, rng_traf_);
        q_ = std::make_unique<PacketQueues>(n_, cfg.buffer_packets);
        harq_ = std::make_unique<HarqPool>(n_, cfg.harq_processes, cfg.harq_max_tx, cfg.harq_combining == "ir");
        sched_ = make_scheduler(sched_name, n_);

        for (int g = 0; g < nsb_; ++g)
            rbg_prb_.push_back(uint16_t(std::min(cfg.subband_prbs, cfg.n_prb - g * cfg.subband_prbs)));
        olla_.assign(npad_, 0.0f);
        avg_.assign(npad_, 1.0f);
        need_.assign(npad_, 0);
        elig_.assign(npad_, 0);
        hol_.assign(npad_, 0.0f);
        gbr_.assign(npad_, 0.0f);
        tclass_.assign(npad_, 0);
        known_.assign(size_t(nsb_) * npad_, LinkTables::kLutMinDb);
        cqi_valid_.assign(n_, 0);
        served_.assign(n_, 0.0);
        delivered_.assign(n_, 0);
        fb_offered_.assign(n_, 0);
        for (int u = 0; u < n_; ++u) {
            tclass_[u] = uint8_t(traffic_->cls(u));
            gbr_[u] = traffic_->gbr_bits_per_slot(u);
        }
        retx_.reserve(size_t(n_) * cfg.harq_processes);
        buckets_ = cfg.k1_slots + 1;
        fb_.resize(size_t(buckets_) * kMaxAllocPerSlot);
        fb_n_.assign(buckets_, 0);
        rep_cap_ = size_t(n_) * size_t(cfg.cqi_delay_slots / cfg.cqi_period_slots + 2) + 8;
        rep_ue_.resize(rep_cap_);
        rep_arrival_.resize(rep_cap_);
        rep_cqi_.resize(rep_cap_ * nsb_);

        in_.n_ue = n_;
        in_.n_pad = npad_;
        in_.n_rbg = nsb_;
        in_.rbg_prb = rbg_prb_.data();
        in_.pdcch_max = cfg.pdcch_max_ue;
        in_.olla_db = olla_.data();
        in_.avg_thr = avg_.data();
        in_.need_bytes = need_.data();
        in_.eligible = elig_.data();
        in_.tclass = tclass_.data();
        in_.hol_ms = hol_.data();
        in_.gbr_bits = gbr_.data();
        in_.known_db = known_.data();
        in_.voice_budget_ms = float(cfg.voice_budget_ms);
        in_.voice_urgent_frac = float(cfg.voice_urgent_frac);
        in_.lt = &lt_;

        const long ns = cfg.n_slots();
        res_.sched_ns.reserve(size_t(ns));
        res_.win_tx.assign(size_t(ns / cfg.bler_window_slots + 1), 0);
        res_.win_nack.assign(res_.win_tx.size(), 0);
    }

    SimResult run() {
        const uint32_t ns = uint32_t(cfg_.n_slots());
        for (uint32_t s = 0; s < ns; ++s) step(s);
        finish();
        return std::move(res_);
    }

private:
    void step(uint32_t s) {
        Counters& c = res_.c;
        // 1. traffic arrivals
        traffic_->generate(s, rng_traf_, *q_, tc_);
        // 2. voice packets past their budget are dropped
        const double budget = cfg_.voice_budget_ms;
        for (int u : traffic_->voice_ues())
            while (!q_->empty(u) && double(s - q_->head_arrival(u)) * kSlotMs > budget) {
                c.dropped_late_bytes += q_->drop_head(u);
                ++c.voice_late_pkts;
            }
        // 3. channel
        chan_->step(s, rng_chan_);
        // 4. CQI: UEs measure on their period, report arrives after the delay
        const uint32_t per = uint32_t(cfg_.cqi_period_slots);
        for (int u = 0; u < n_; ++u) {
            if ((s + uint32_t(u)) % per != 0) continue;
            const float* sinr = chan_->sinr(u);
            const size_t slot_idx = (rep_head_ + rep_n_) % rep_cap_;
            for (int g = 0; g < nsb_; ++g)
                rep_cqi_[slot_idx * nsb_ + g] =
                    uint8_t(lt_.cqi_from_sinr(10.0f * std::log10(std::max(sinr[g], 1e-12f))));
            rep_ue_[slot_idx] = uint16_t(u);
            rep_arrival_[slot_idx] = s + uint32_t(cfg_.cqi_delay_slots);
            ++rep_n_;
        }
        while (rep_n_ > 0 && rep_arrival_[rep_head_] <= s) {
            const int u = rep_ue_[rep_head_];
            for (int g = 0; g < nsb_; ++g)
                known_[size_t(g) * npad_ + u] = lt_.sinr_from_cqi(rep_cqi_[rep_head_ * nsb_ + g]);
            cqi_valid_[u] = 1;
            rep_head_ = (rep_head_ + 1) % rep_cap_;
            --rep_n_;
        }
        // 5. HARQ-ACK feedback due now
        const int b = int(s % uint32_t(buckets_));
        for (int i = 0; i < fb_n_[b]; ++i) feedback(s, fb_[size_t(b) * kMaxAllocPerSlot + i]);
        fb_n_[b] = 0;

        // 6. scheduler input
        for (int u = 0; u < n_; ++u) {
            const bool full = TrafficClass(tclass_[u]) == TrafficClass::FullBuffer;
            need_[u] = full ? kFullBufferNeed : q_->bytes(u);
            hol_[u] = (!full && !q_->empty(u)) ? float(double(s - q_->head_arrival(u)) * kSlotMs) : 0.0f;
            elig_[u] = need_[u] > 0 && harq_->free_count(u) > 0 && cqi_valid_[u];
        }
        in_.slot = s;
        in_.retx = retx_.data();
        in_.n_retx = int(retx_.size());

        // 7. schedule (this is the part that has to fit the real-time budget)
        const auto t0 = std::chrono::steady_clock::now();
        sched_->schedule(in_, out_);
        const auto t1 = std::chrono::steady_clock::now();
        res_.sched_ns.push_back(float(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count()));

        // 8. transmit
        bool any_retx = false;
        const int fb_b = int((s + uint32_t(cfg_.k1_slots)) % uint32_t(buckets_));
        for (int i = 0; i < out_.n; ++i) {
            const Allocation& a = out_.a[i];
            transmit(s, a, fb_b);
            any_retx |= a.retx;
        }
        if (any_retx)
            retx_.erase(std::remove_if(retx_.begin(), retx_.end(),
                                       [this](const RetxReq& r) {
                                           return harq_->state(r.ue, r.pid) != HarqPool::State::RetxPending;
                                       }),
                        retx_.end());
        c.dci += uint64_t(out_.n);
        c.rbg_total += uint64_t(nsb_);

        // 9. PF averages
        const float alpha = float(1.0 / cfg_.pf_window_slots);
        for (int u = 0; u < n_; ++u) {
            avg_[u] = (1.0f - alpha) * avg_[u] + alpha * float(served_[u]);
            served_[u] = 0.0;
        }
        ++c.slots;
    }

    void transmit(uint32_t s, const Allocation& a, int fb_b) {
        Counters& c = res_.c;
        const int u = a.ue;
        const float* sinr = chan_->sinr(u);
        double cap = 0.0;
        for (int g = 0; g < nsb_; ++g)
            if (a.rbg_mask >> g & 1u) cap += rbg_prb_[g] * std::log2(1.0 + double(sinr[g]));
        const double eff = std::exp2(cap / a.n_prb) - 1.0;
        const double shannon = cap * kShannonRePerPrb;
        c.rbg_used += uint64_t(std::popcount(a.rbg_mask));
        c.shannon_bits += shannon;

        int p;
        int mcs;
        double comb;
        if (a.retx) {
            p = a.pid;
            mcs = harq_->mcs(u, p);
            comb = harq_->transmit(u, p, eff, shannon);
            ++c.retx_tx;
        } else {
            p = harq_->alloc(u);
            mcs = a.mcs;
            uint32_t payload;
            const uint64_t room = a.tbs / 8;
            if (TrafficClass(tclass_[u]) == TrafficClass::FullBuffer) {
                payload = uint32_t(room);
                fb_offered_[u] += payload;
                c.arrived_bytes += payload;
            } else {
                payload = uint32_t(q_->pop(u, room, [&](uint32_t arrival) { packet_done(s, u, arrival); }));
            }
            harq_->set_tb(u, p, uint8_t(mcs), a.n_prb, a.tbs, payload, a.la_limited);
            ++c.tb_new;
            comb = harq_->transmit(u, p, eff, shannon);
            served_[u] += double(payload) * 8.0;
        }
        const double bl = bler(lt_, mcs, comb, cfg_.bler_slope);
        harq_->set_decoded(u, p, rng_harq_.uniform() >= bl);
        auto& slot = fb_[size_t(fb_b) * kMaxAllocPerSlot + fb_n_[fb_b]++];
        slot.ue = uint16_t(u);
        slot.pid = uint8_t(p);
    }

    void packet_done(uint32_t s, int u, uint32_t arrival) {
        const double d = double(s - arrival) * kSlotMs;
        switch (TrafficClass(tclass_[u])) {
            case TrafficClass::Voice: res_.voice_delay.add(d); break;
            case TrafficClass::Video:
                res_.video_delay.add(d);
                ++res_.c.video_done_pkts;
                if (d > cfg_.video_budget_ms) ++res_.c.video_late_pkts;
                break;
            default: break;
        }
    }

    void feedback(uint32_t s, const RetxReq& f) {
        Counters& c = res_.c;
        const int u = f.ue, p = f.pid;
        const bool ok = harq_->decoded(u, p);
        if (harq_->tx_count(u, p) == 1) {
            const size_t w = s / uint32_t(cfg_.bler_window_slots);
            ++c.first_tx;
            ++res_.win_tx[w];
            if (!ok) ++c.first_nack, ++res_.win_nack[w];
            // OLLA is frozen while the MCS is pinned at a table edge: there it cannot
            // move the BLER, and letting the offset run away hurts once the channel changes.
            if (!harq_->limited(u, p)) {
                ++c.olla_tx;
                if (!ok) ++c.olla_nack;
                olla_[u] = olla_p_.update(olla_[u], ok);
            }
        }
        const uint32_t tbs = harq_->tbs(u, p);
        const double shannon = harq_->shannon_bits(u, p);
        const uint32_t payload = harq_->payload(u, p);
        switch (harq_->feedback(u, p)) {
            case HarqPool::Feedback::Ack:
                ++c.tb_ok;
                c.delivered_bytes += payload;
                delivered_[u] += payload;
                if (double(tbs) > shannon) ++c.shannon_violations;
                break;
            case HarqPool::Feedback::NackRetx:
                ++c.nack_retx;
                retx_.push_back({uint16_t(u), uint8_t(p), harq_->mcs(u, p), harq_->n_prb(u, p)});
                break;
            case HarqPool::Feedback::NackDrop:
                ++c.harq_fail;
                c.harq_lost_bytes += payload;
                break;
        }
    }

    void finish() {
        Counters& c = res_.c;
        c.arrived_bytes += tc_.arrived_bytes;
        c.dropped_overflow_bytes += tc_.overflow_bytes;
        c.voice_pkts = tc_.voice_pkts;
        c.video_pkts = tc_.video_pkts;
        c.ftp_files = tc_.ftp_files;
        for (int u = 0; u < n_; ++u) c.in_buffer_bytes += q_->bytes(u);
        c.in_harq_bytes = harq_->bytes_in_flight();
        c.tb_open_end = harq_->open_count();
        c.retx_pending_end = retx_.size();
        res_.cfg = cfg_;
        for (int u = 0; u < n_; ++u) {
            UeStats st;
            st.cell = cell_;
            st.ue = u;
            st.cls = TrafficClass(tclass_[u]);
            st.speed_kmh = speed_[u];
            st.geometry_db = chan_->geometry_db(u);
            st.dist_m = chan_->distance_m(u);
            st.delivered_bytes = delivered_[u];
            st.arrived_bytes = st.cls == TrafficClass::FullBuffer ? fb_offered_[u] : q_->offered(u);
            st.gbr_mbps = float(gbr_[u] / kSlotSec / 1e6);
            res_.ues.push_back(st);
        }
    }

    const Config& cfg_;
    int cell_, n_, npad_, nsb_;
    const LinkTables& lt_;
    Rng rng_drop_, rng_chan_, rng_traf_, rng_harq_;
    OllaParams olla_p_;
    std::vector<float> speed_;
    std::unique_ptr<Channel> chan_;
    std::unique_ptr<TrafficGen> traffic_;
    std::unique_ptr<PacketQueues> q_;
    std::unique_ptr<HarqPool> harq_;
    std::unique_ptr<Scheduler> sched_;
    TrafficCounters tc_;

    std::vector<uint16_t> rbg_prb_;
    std::vector<float> olla_, avg_, hol_, gbr_, known_;
    std::vector<uint64_t> need_;
    std::vector<uint8_t> elig_, tclass_, cqi_valid_;
    std::vector<double> served_;
    std::vector<uint64_t> delivered_, fb_offered_;
    std::vector<RetxReq> retx_;
    int buckets_ = 0;
    std::vector<RetxReq> fb_;  // (ue, pid) per feedback bucket
    std::vector<int> fb_n_;
    size_t rep_cap_ = 0, rep_head_ = 0, rep_n_ = 0;
    std::vector<uint16_t> rep_ue_;
    std::vector<uint32_t> rep_arrival_;
    std::vector<uint8_t> rep_cqi_;

    SchedInput in_;
    SchedOutput out_;
    SimResult res_;
};

}  // namespace

SimResult run_cell(const Config& cfg, int cell, const std::string& scheduler, uint64_t seed) {
    CellSim sim(cfg, cell, scheduler, seed);
    SimResult r = sim.run();
    r.scheduler = scheduler;
    r.seed = seed;
    return r;
}

SimResult run_simulation(const Config& cfg, const std::string& scheduler, uint64_t seed) {
    validate(cfg);
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<SimResult> parts(cfg.cells);
    const int threads = cfg.threads > 0 ? cfg.threads : cfg.cells;
    if (threads <= 1 || cfg.cells == 1) {
        for (int c = 0; c < cfg.cells; ++c) parts[c] = run_cell(cfg, c, scheduler, seed);
    } else {
        std::vector<std::exception_ptr> err(cfg.cells);
        std::vector<std::thread> th;
        for (int c = 0; c < cfg.cells; ++c)
            th.emplace_back([&, c] {
                try {
                    parts[c] = run_cell(cfg, c, scheduler, seed);
                } catch (...) {
                    err[c] = std::current_exception();
                }
            });
        for (auto& t : th) t.join();
        for (auto& e : err)
            if (e) std::rethrow_exception(e);
    }
    SimResult r = std::move(parts[0]);
    for (int c = 1; c < cfg.cells; ++c) r.merge(parts[c]);
    r.cfg = cfg;
    r.scheduler = scheduler;
    r.seed = seed;
    r.wall_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    return r;
}

}  // namespace nrsim
