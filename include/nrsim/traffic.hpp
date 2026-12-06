#pragma once
// Traffic models (VoNR, CBR video, FTP model 3, full buffer) and per-UE packet buffers
// with arrival-time tracking. All storage is preallocated; no heap use per slot.
#include <cstdint>
#include <vector>

#include "nrsim/config.hpp"
#include "nrsim/rng.hpp"
#include "nrsim/types.hpp"

namespace nrsim {

// Fixed-capacity FIFO of packets per UE, flat arrays (struct-of-arrays).
class PacketQueues {
public:
    PacketQueues(int n_ue, int capacity);

    bool push(int u, uint32_t arrival_slot, uint32_t bytes);  // false = buffer full
    uint64_t bytes(int u) const { return bytes_[u]; }
    uint64_t offered(int u) const { return offered_[u]; }  // all bytes ever offered (incl. overflow)
    bool empty(int u) const { return count_[u] == 0; }
    uint32_t head_arrival(int u) const { return arr_[idx(u, head_[u])]; }
    uint32_t drop_head(int u);  // returns dropped bytes

    // Remove up to n bytes from the front. on_done(arrival_slot) is called for every
    // packet whose last byte left the buffer. Returns bytes removed.
    template <class F>
    uint64_t pop(int u, uint64_t n, F&& on_done) {
        uint64_t taken = 0;
        while (n > 0 && count_[u] > 0) {
            const size_t i = idx(u, head_[u]);
            const uint32_t take = uint32_t(n < left_[i] ? n : left_[i]);
            left_[i] -= take;
            n -= take;
            taken += take;
            if (left_[i] == 0) {
                on_done(arr_[i]);
                head_[u] = (head_[u] + 1) % cap_;
                --count_[u];
            }
        }
        bytes_[u] -= taken;
        return taken;
    }

private:
    size_t idx(int u, uint32_t k) const { return size_t(u) * cap_ + k; }
    uint32_t cap_;
    std::vector<uint32_t> arr_, left_;
    std::vector<uint32_t> head_, count_;
    std::vector<uint64_t> bytes_, offered_;
};

struct TrafficCounters {
    uint64_t arrived_bytes = 0;
    uint64_t overflow_bytes = 0;
    uint64_t voice_pkts = 0;
    uint64_t video_pkts = 0;
    uint64_t ftp_files = 0;
};

class TrafficGen {
public:
    TrafficGen(const Config& cfg, int n_ue, Rng& rng);

    // Generate arrivals for this slot into the queues.
    void generate(uint32_t slot, Rng& rng, PacketQueues& q, TrafficCounters& c);

    TrafficClass cls(int u) const { return cls_[u]; }
    const uint8_t* cls_raw() const { return reinterpret_cast<const uint8_t*>(cls_.data()); }
    // Guaranteed bit rate in bits per slot (video only, else 0).
    float gbr_bits_per_slot(int u) const { return gbr_[u]; }
    const float* gbr_raw() const { return gbr_.data(); }
    const std::vector<int>& voice_ues() const { return voice_; }

private:
    std::vector<TrafficClass> cls_;
    std::vector<float> gbr_;
    std::vector<int> voice_, video_, ftp_;
    std::vector<uint32_t> voice_next_;
    std::vector<double> video_credit_, video_bytes_per_slot_;
    std::vector<double> ftp_next_;
    uint32_t voice_period_slots_;
    uint32_t voice_bytes_, video_pkt_bytes_;
    double ftp_mean_gap_slots_, ftp_mu_, ftp_sigma_, ftp_max_bytes_;
};

}  // namespace nrsim
