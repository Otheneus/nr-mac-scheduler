#include "nrsim/traffic.hpp"

#include <algorithm>
#include <cmath>

namespace nrsim {

PacketQueues::PacketQueues(int n_ue, int capacity)
    : cap_(uint32_t(capacity)),
      arr_(size_t(n_ue) * capacity, 0),
      left_(size_t(n_ue) * capacity, 0),
      head_(n_ue, 0),
      count_(n_ue, 0),
      bytes_(n_ue, 0),
      offered_(n_ue, 0) {}

bool PacketQueues::push(int u, uint32_t arrival_slot, uint32_t bytes) {
    offered_[u] += bytes;
    if (count_[u] >= cap_) return false;
    const size_t i = idx(u, (head_[u] + count_[u]) % cap_);
    arr_[i] = arrival_slot;
    left_[i] = bytes;
    ++count_[u];
    bytes_[u] += bytes;
    return true;
}

uint32_t PacketQueues::drop_head(int u) {
    const size_t i = idx(u, head_[u]);
    const uint32_t b = left_[i];
    left_[i] = 0;
    head_[u] = (head_[u] + 1) % cap_;
    --count_[u];
    bytes_[u] -= b;
    return b;
}

TrafficGen::TrafficGen(const Config& cfg, int n_ue, Rng& rng) : cls_(n_ue), gbr_(n_ue, 0.0f) {
    // Split UEs by the configured mix (largest remainder), then shuffle.
    const double tot = cfg.mix_voice + cfg.mix_video + cfg.mix_ftp + cfg.mix_full_buffer;
    const double frac[4] = {cfg.mix_full_buffer / tot, cfg.mix_voice / tot, cfg.mix_video / tot,
                            cfg.mix_ftp / tot};
    int count[4];
    int assigned = 0;
    for (int k = 0; k < 4; ++k) assigned += (count[k] = int(std::floor(frac[k] * n_ue)));
    while (assigned < n_ue) {
        int best = 0;
        double best_rem = -1.0;
        for (int k = 0; k < 4; ++k) {
            const double rem = frac[k] * n_ue - count[k];
            if (frac[k] > 0 && rem > best_rem) best_rem = rem, best = k;
        }
        ++count[best];
        ++assigned;
    }
    int u = 0;
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < count[k]; ++i) cls_[u++] = TrafficClass(k);
    for (int i = n_ue - 1; i > 0; --i) std::swap(cls_[i], cls_[rng.below(uint32_t(i + 1))]);

    voice_period_slots_ = uint32_t(std::max(1L, std::lround(cfg.voice_period_ms / kSlotMs)));
    voice_bytes_ = uint32_t(cfg.voice_packet_bytes);
    video_pkt_bytes_ = uint32_t(cfg.video_packet_bytes);
    ftp_mean_gap_slots_ = cfg.ftp_rate_hz > 0 ? 1.0 / (cfg.ftp_rate_hz * kSlotSec) : 1e30;
    const double mean = cfg.ftp_mean_file_mb * 1e6;
    ftp_sigma_ = cfg.ftp_sigma;
    ftp_mu_ = std::log(mean) - 0.5 * ftp_sigma_ * ftp_sigma_;
    ftp_max_bytes_ = cfg.ftp_max_file_mb * 1e6;

    voice_next_.assign(n_ue, 0);
    video_credit_.assign(n_ue, 0.0);
    video_bytes_per_slot_.assign(n_ue, 0.0);
    ftp_next_.assign(n_ue, 0.0);
    for (int i = 0; i < n_ue; ++i) {
        switch (cls_[i]) {
            case TrafficClass::Voice:
                voice_.push_back(i);
                voice_next_[i] = rng.below(voice_period_slots_);
                break;
            case TrafficClass::Video: {
                video_.push_back(i);
                const double mbps =
                    cfg.video_min_mbps + (cfg.video_max_mbps - cfg.video_min_mbps) * rng.uniform();
                video_bytes_per_slot_[i] = mbps * 1e6 / 8.0 * kSlotSec;
                video_credit_[i] = rng.uniform() * video_pkt_bytes_;
                gbr_[i] = float(mbps * 1e6 * kSlotSec);
                break;
            }
            case TrafficClass::Ftp:
                ftp_.push_back(i);
                ftp_next_[i] = rng.exponential(ftp_mean_gap_slots_);
                break;
            case TrafficClass::FullBuffer: break;
        }
    }
}

void TrafficGen::generate(uint32_t slot, Rng& rng, PacketQueues& q, TrafficCounters& c) {
    for (int u : voice_) {
        if (slot < voice_next_[u]) continue;
        voice_next_[u] += voice_period_slots_;
        ++c.voice_pkts;
        c.arrived_bytes += voice_bytes_;
        if (!q.push(u, slot, voice_bytes_)) c.overflow_bytes += voice_bytes_;
    }
    for (int u : video_) {
        video_credit_[u] += video_bytes_per_slot_[u];
        while (video_credit_[u] >= video_pkt_bytes_) {
            video_credit_[u] -= video_pkt_bytes_;
            ++c.video_pkts;
            c.arrived_bytes += video_pkt_bytes_;
            if (!q.push(u, slot, video_pkt_bytes_)) c.overflow_bytes += video_pkt_bytes_;
        }
    }
    for (int u : ftp_) {
        while (ftp_next_[u] <= double(slot)) {
            ftp_next_[u] += rng.exponential(ftp_mean_gap_slots_);
            double size = std::exp(ftp_mu_ + ftp_sigma_ * rng.normal());
            size = std::clamp(size, 1.0, ftp_max_bytes_);
            const uint32_t b = uint32_t(size);
            ++c.ftp_files;
            c.arrived_bytes += b;
            if (!q.push(u, slot, b)) c.overflow_bytes += b;
        }
    }
}

}  // namespace nrsim
