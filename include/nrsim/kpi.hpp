#pragma once
// KPI collection and reporting.
#include <cstdint>
#include <string>
#include <vector>

#include "nrsim/config.hpp"
#include "nrsim/types.hpp"

namespace nrsim {

struct UeStats {
    int cell = 0;
    int ue = 0;
    TrafficClass cls = TrafficClass::FullBuffer;
    float speed_kmh = 0;
    float geometry_db = 0;
    float dist_m = 0;
    uint64_t delivered_bytes = 0;
    uint64_t arrived_bytes = 0;
    float gbr_mbps = 0;
};

// Byte/packet/TB counters. Conservation invariant (checked in tests):
// arrived = delivered + harq_lost + dropped_late + dropped_overflow + in_buffer + in_harq
struct Counters {
    uint64_t slots = 0;
    uint64_t arrived_bytes = 0;
    uint64_t delivered_bytes = 0;
    uint64_t harq_lost_bytes = 0;
    uint64_t dropped_late_bytes = 0;
    uint64_t dropped_overflow_bytes = 0;
    uint64_t in_buffer_bytes = 0;
    uint64_t in_harq_bytes = 0;

    uint64_t voice_pkts = 0, voice_late_pkts = 0;
    uint64_t video_pkts = 0, video_done_pkts = 0, video_late_pkts = 0;
    uint64_t ftp_files = 0;

    uint64_t first_tx = 0, first_nack = 0;        // first transmissions
    uint64_t olla_tx = 0, olla_nack = 0;          // first tx where MCS was not table-limited
    uint64_t retx_tx = 0;                         // retransmissions sent
    uint64_t nack_retx = 0;                       // NACKs that asked for a retransmission
    uint64_t harq_fail = 0;                       // TBs dropped after max_tx
    uint64_t tb_ok = 0;
    uint64_t tb_new = 0;                          // new TBs sent
    uint64_t tb_open_end = 0;                     // TBs still in HARQ at the end
    uint64_t retx_pending_end = 0;                // retx requests not yet served at the end
    uint64_t rbg_used = 0, rbg_total = 0;
    uint64_t dci = 0;
    double shannon_bits = 0.0;                    // Shannon capacity of all used resources
    uint64_t shannon_violations = 0;              // decoded TBs above their own capacity

    void add(const Counters& o);
};

class DelayHist {
public:
    static constexpr double kBinMs = 0.5;
    static constexpr int kBins = 4001;  // up to 2 s
    DelayHist() : c_(kBins, 0) {}
    void add(double ms) {
        int b = int(ms / kBinMs);
        c_[b < 0 ? 0 : (b >= kBins ? kBins - 1 : b)]++;
        ++n_;
    }
    void merge(const DelayHist& o) {
        for (int i = 0; i < kBins; ++i) c_[i] += o.c_[i];
        n_ += o.n_;
    }
    uint64_t count() const { return n_; }
    double percentile(double p) const;

private:
    std::vector<uint64_t> c_;
    uint64_t n_ = 0;
};

struct SimResult {
    Config cfg;
    std::string scheduler;
    uint64_t seed = 0;
    std::vector<UeStats> ues;
    Counters c;
    DelayHist voice_delay, video_delay;
    std::vector<float> sched_ns;                 // scheduler wall time per cell-slot
    std::vector<uint64_t> win_tx, win_nack;      // first-tx BLER per window
    double wall_s = 0.0;

    void merge(const SimResult& o);
    std::string to_json() const;
    void write_ue_csv(const std::string& path) const;
    void write_bler_csv(const std::string& path) const;
    std::string summary_text() const;
};

double percentile(std::vector<double> v, double p);  // p in [0, 100]
double jain_index(const std::vector<double>& x);

}  // namespace nrsim
