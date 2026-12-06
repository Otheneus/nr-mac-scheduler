#include "nrsim/kpi.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

namespace nrsim {

void Counters::add(const Counters& o) {
    slots += o.slots;
    arrived_bytes += o.arrived_bytes;
    delivered_bytes += o.delivered_bytes;
    harq_lost_bytes += o.harq_lost_bytes;
    dropped_late_bytes += o.dropped_late_bytes;
    dropped_overflow_bytes += o.dropped_overflow_bytes;
    in_buffer_bytes += o.in_buffer_bytes;
    in_harq_bytes += o.in_harq_bytes;
    voice_pkts += o.voice_pkts;
    voice_late_pkts += o.voice_late_pkts;
    video_pkts += o.video_pkts;
    video_done_pkts += o.video_done_pkts;
    video_late_pkts += o.video_late_pkts;
    ftp_files += o.ftp_files;
    first_tx += o.first_tx;
    first_nack += o.first_nack;
    olla_tx += o.olla_tx;
    olla_nack += o.olla_nack;
    retx_tx += o.retx_tx;
    nack_retx += o.nack_retx;
    harq_fail += o.harq_fail;
    tb_ok += o.tb_ok;
    tb_new += o.tb_new;
    tb_open_end += o.tb_open_end;
    retx_pending_end += o.retx_pending_end;
    rbg_used += o.rbg_used;
    rbg_total += o.rbg_total;
    dci += o.dci;
    shannon_bits += o.shannon_bits;
    shannon_violations += o.shannon_violations;
}

double DelayHist::percentile(double p) const {
    if (n_ == 0) return 0.0;
    const double target = p / 100.0 * double(n_);
    uint64_t acc = 0;
    for (int i = 0; i < kBins; ++i) {
        acc += c_[i];
        if (double(acc) >= target) return (i + 1) * kBinMs;  // upper bin edge
    }
    return kBins * kBinMs;
}

double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    const double pos = p / 100.0 * double(v.size() - 1);
    const size_t lo = size_t(std::floor(pos));
    const size_t hi = std::min(lo + 1, v.size() - 1);
    return v[lo] + (pos - double(lo)) * (v[hi] - v[lo]);
}

double jain_index(const std::vector<double>& x) {
    if (x.empty()) return 0.0;
    double s = 0.0, s2 = 0.0;
    for (double v : x) s += v, s2 += v * v;
    return s2 > 0.0 ? s * s / (double(x.size()) * s2) : 1.0;
}

void SimResult::merge(const SimResult& o) {
    ues.insert(ues.end(), o.ues.begin(), o.ues.end());
    c.add(o.c);
    voice_delay.merge(o.voice_delay);
    video_delay.merge(o.video_delay);
    sched_ns.insert(sched_ns.end(), o.sched_ns.begin(), o.sched_ns.end());
    if (win_tx.size() < o.win_tx.size()) {
        win_tx.resize(o.win_tx.size(), 0);
        win_nack.resize(o.win_nack.size(), 0);
    }
    for (size_t i = 0; i < o.win_tx.size(); ++i) win_tx[i] += o.win_tx[i], win_nack[i] += o.win_nack[i];
}

namespace {

struct ClassStats {
    int n = 0;
    double mean = 0, p5 = 0, p50 = 0, p95 = 0, jain = 0;
};

ClassStats class_stats(const SimResult& r, int cls) {  // cls < 0 = all
    std::vector<double> t;
    for (const auto& u : r.ues)
        if (cls < 0 || int(u.cls) == cls) t.push_back(double(u.delivered_bytes) * 8.0 / r.cfg.duration_s / 1e6);
    ClassStats s;
    s.n = int(t.size());
    if (t.empty()) return s;
    double sum = 0;
    for (double v : t) sum += v;
    s.mean = sum / double(t.size());
    s.p5 = percentile(t, 5);
    s.p50 = percentile(t, 50);
    s.p95 = percentile(t, 95);
    s.jain = jain_index(t);
    return s;
}

std::string fmt(double v) {
    if (!std::isfinite(v)) return "null";
    char b[64];
    std::snprintf(b, sizeof b, "%.6g", v);
    return b;
}

struct Latency {
    double p50 = 0, p99 = 0, p999 = 0, max = 0, mean = 0;
};

Latency latency(const std::vector<float>& ns) {
    Latency l;
    if (ns.empty()) return l;
    std::vector<float> v(ns);
    std::sort(v.begin(), v.end());
    auto q = [&](double p) { return double(v[std::min(v.size() - 1, size_t(p / 100.0 * double(v.size())))]) / 1e3; };
    l.p50 = q(50);
    l.p99 = q(99);
    l.p999 = q(99.9);
    l.max = double(v.back()) / 1e3;
    double s = 0;
    for (float x : v) s += x;
    l.mean = s / double(v.size()) / 1e3;
    return l;
}

}  // namespace

std::string SimResult::to_json() const {
    std::ostringstream o;
    const double dur = cfg.duration_s;
    const Latency lat = latency(sched_ns);
    uint64_t gbr_ok = 0, gbr_n = 0;
    for (const auto& u : ues)
        if (u.cls == TrafficClass::Video) {
            ++gbr_n;
            if (double(u.delivered_bytes) >= 0.95 * double(u.arrived_bytes)) ++gbr_ok;
        }
    const uint64_t accounted = c.delivered_bytes + c.harq_lost_bytes + c.dropped_late_bytes +
                               c.dropped_overflow_bytes + c.in_buffer_bytes + c.in_harq_bytes;
    o << "{\n";
    o << "  \"scheduler\": \"" << scheduler << "\",\n";
    o << "  \"seed\": " << seed << ",\n";
    o << "  \"cells\": " << cfg.cells << ",\n";
    o << "  \"ues_per_cell\": " << cfg.ues_per_cell << ",\n";
    o << "  \"duration_s\": " << fmt(dur) << ",\n";
    o << "  \"slots\": " << c.slots << ",\n";
    o << "  \"wall_s\": " << fmt(wall_s) << ",\n";
    o << "  \"cell_throughput_mbps\": " << fmt(double(c.delivered_bytes) * 8.0 / dur / cfg.cells / 1e6) << ",\n";
    o << "  \"shannon_bound_mbps\": " << fmt(c.shannon_bits / dur / cfg.cells / 1e6) << ",\n";
    o << "  \"shannon_violations\": " << c.shannon_violations << ",\n";
    o << "  \"classes\": {\n";
    const char* names[] = {"all", "full_buffer", "voice", "video", "ftp"};
    for (int k = -1; k < 4; ++k) {
        const ClassStats s = class_stats(*this, k);
        o << "    \"" << names[k + 1] << "\": {\"n\": " << s.n << ", \"mean_mbps\": " << fmt(s.mean)
          << ", \"p5_mbps\": " << fmt(s.p5) << ", \"p50_mbps\": " << fmt(s.p50)
          << ", \"p95_mbps\": " << fmt(s.p95) << ", \"jain\": " << fmt(s.jain) << "}"
          << (k < 3 ? ",\n" : "\n");
    }
    o << "  },\n";
    o << "  \"voice\": {\"packets\": " << c.voice_pkts << ", \"late\": " << c.voice_late_pkts
      << ", \"late_pct\": " << fmt(c.voice_pkts ? 100.0 * double(c.voice_late_pkts) / double(c.voice_pkts) : 0.0)
      << ", \"delay_p50_ms\": " << fmt(voice_delay.percentile(50))
      << ", \"delay_p99_ms\": " << fmt(voice_delay.percentile(99)) << "},\n";
    o << "  \"video\": {\"packets\": " << c.video_pkts << ", \"late_pct\": "
      << fmt(c.video_done_pkts ? 100.0 * double(c.video_late_pkts) / double(c.video_done_pkts) : 0.0)
      << ", \"delay_p99_ms\": " << fmt(video_delay.percentile(99))
      << ", \"gbr_satisfied_pct\": " << fmt(gbr_n ? 100.0 * double(gbr_ok) / double(gbr_n) : 0.0) << "},\n";
    o << "  \"ftp_files\": " << c.ftp_files << ",\n";
    o << "  \"link\": {\"first_tx\": " << c.first_tx
      << ", \"bler_first_tx\": " << fmt(c.first_tx ? double(c.first_nack) / double(c.first_tx) : 0.0)
      << ", \"bler_olla_controllable\": " << fmt(c.olla_tx ? double(c.olla_nack) / double(c.olla_tx) : 0.0)
      << ", \"olla_controllable_share\": " << fmt(c.first_tx ? double(c.olla_tx) / double(c.first_tx) : 0.0)
      << ", \"residual_bler\": " << fmt(c.first_tx ? double(c.harq_fail) / double(c.first_tx) : 0.0)
      << ", \"tb_new\": " << c.tb_new << ", \"tb_ok\": " << c.tb_ok << ", \"tb_open_end\": " << c.tb_open_end
      << ", \"retx\": " << c.retx_tx << ", \"nack_retx\": " << c.nack_retx
      << ", \"retx_pending_end\": " << c.retx_pending_end << ", \"harq_fail\": " << c.harq_fail
      << ", \"rbg_utilisation\": " << fmt(c.rbg_total ? double(c.rbg_used) / double(c.rbg_total) : 0.0)
      << ", \"dci_per_slot\": " << fmt(c.slots ? double(c.dci) / double(c.slots) : 0.0) << "},\n";
    o << "  \"sched_latency_us\": {\"p50\": " << fmt(lat.p50) << ", \"p99\": " << fmt(lat.p99)
      << ", \"p999\": " << fmt(lat.p999) << ", \"max\": " << fmt(lat.max) << ", \"mean\": " << fmt(lat.mean)
      << "},\n";
    o << "  \"bytes\": {\"arrived\": " << c.arrived_bytes << ", \"delivered\": " << c.delivered_bytes
      << ", \"harq_lost\": " << c.harq_lost_bytes << ", \"dropped_late\": " << c.dropped_late_bytes
      << ", \"dropped_overflow\": " << c.dropped_overflow_bytes << ", \"in_buffer\": " << c.in_buffer_bytes
      << ", \"in_harq\": " << c.in_harq_bytes << ", \"balanced\": " << (accounted == c.arrived_bytes ? "true" : "false")
      << "}\n";
    o << "}\n";
    return o.str();
}

void SimResult::write_ue_csv(const std::string& path) const {
    std::ofstream f(path);
    f << "cell,ue,class,speed_kmh,geometry_db,dist_m,thr_mbps,offered_mbps\n";
    for (const auto& u : ues)
        f << u.cell << ',' << u.ue << ',' << to_string(u.cls) << ',' << u.speed_kmh << ',' << u.geometry_db << ','
          << u.dist_m << ',' << double(u.delivered_bytes) * 8.0 / cfg.duration_s / 1e6 << ','
          << (u.cls == TrafficClass::FullBuffer ? -1.0 : double(u.arrived_bytes) * 8.0 / cfg.duration_s / 1e6)
          << '\n';
}

void SimResult::write_bler_csv(const std::string& path) const {
    std::ofstream f(path);
    f << "t_s,first_tx,nack,bler\n";
    for (size_t i = 0; i < win_tx.size(); ++i)
        f << double(i + 1) * cfg.bler_window_slots * kSlotSec << ',' << win_tx[i] << ',' << win_nack[i] << ','
          << (win_tx[i] ? double(win_nack[i]) / double(win_tx[i]) : 0.0) << '\n';
}

std::string SimResult::summary_text() const {
    const Latency lat = latency(sched_ns);
    const ClassStats all = class_stats(*this, -1);
    char b[512];
    std::snprintf(b, sizeof b,
                  "%-9s cell %.1f Mbps | user p5 %.3f Mbps jain %.3f | voice late %.2f%% | BLER1 %.3f | "
                  "sched p50 %.1f us p99 %.1f us | wall %.1f s\n",
                  scheduler.c_str(), double(c.delivered_bytes) * 8.0 / cfg.duration_s / cfg.cells / 1e6, all.p5,
                  all.jain, c.voice_pkts ? 100.0 * double(c.voice_late_pkts) / double(c.voice_pkts) : 0.0,
                  c.first_tx ? double(c.first_nack) / double(c.first_tx) : 0.0, lat.p50, lat.p99, wall_s);
    return b;
}

}  // namespace nrsim
