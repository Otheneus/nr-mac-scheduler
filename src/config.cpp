// Minimal YAML reader for flat/nested "key: value" scenario files.
// Nested keys become dotted names ("cqi:\n  period_slots: 10" -> "cqi.period_slots").
#include "nrsim/config.hpp"

#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <stdexcept>

namespace nrsim {
namespace {

std::string trim(const std::string& s) {
    const auto b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return {};
    const auto e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

std::string unquote(std::string v) {
    v = trim(v);
    if (v.size() >= 2 && (v.front() == '"' || v.front() == '\'') && v.back() == v.front())
        v = v.substr(1, v.size() - 2);
    return v;
}

bool parse_bool(const std::string& raw) {
    const std::string v = unquote(raw);
    if (v == "true" || v == "1" || v == "yes" || v == "on") return true;
    if (v == "false" || v == "0" || v == "no" || v == "off") return false;
    throw std::runtime_error("bad bool: " + raw);
}

double parse_double(const std::string& raw) {
    const std::string v = unquote(raw);
    if (v == "nan" || v == "null" || v == "~" || v.empty()) return NAN;
    size_t pos = 0;
    const double d = std::stod(v, &pos);
    if (pos != v.size()) throw std::runtime_error("bad number: " + raw);
    return d;
}

int parse_int(const std::string& raw) {
    const std::string v = unquote(raw);
    size_t pos = 0;
    const int i = std::stoi(v, &pos);
    if (pos != v.size()) throw std::runtime_error("bad integer: " + raw);
    return i;
}

std::vector<double> parse_list(const std::string& raw) {
    std::string v = trim(raw);
    if (!v.empty() && v.front() == '[') {
        if (v.back() != ']') throw std::runtime_error("bad list: " + raw);
        v = v.substr(1, v.size() - 2);
    }
    std::vector<double> out;
    std::stringstream ss(v);
    std::string item;
    while (std::getline(ss, item, ',')) {
        item = trim(item);
        if (!item.empty()) out.push_back(parse_double(item));
    }
    if (out.empty()) throw std::runtime_error("empty list: " + raw);
    return out;
}

using Setter = std::function<void(Config&, const std::string&)>;

#define NR_INT(key, f) {key, [](Config& c, const std::string& v) { c.f = parse_int(v); }}
#define NR_DBL(key, f) {key, [](Config& c, const std::string& v) { c.f = parse_double(v); }}
#define NR_BOOL(key, f) {key, [](Config& c, const std::string& v) { c.f = parse_bool(v); }}
#define NR_STR(key, f) {key, [](Config& c, const std::string& v) { c.f = unquote(v); }}

const std::map<std::string, Setter>& setters() {
    static const std::map<std::string, Setter> m = {
        NR_INT("cells", cells),
        NR_INT("ues_per_cell", ues_per_cell),
        NR_DBL("duration_s", duration_s),
        NR_DBL("carrier_ghz", carrier_ghz),
        NR_INT("n_prb", n_prb),
        NR_DBL("isd_m", isd_m),
        NR_DBL("tx_power_dbm", tx_power_dbm),
        NR_DBL("bs_gain_dbi", bs_gain_dbi),
        NR_DBL("noise_figure_db", noise_figure_db),
        NR_DBL("bs_height_m", bs_height_m),
        NR_DBL("ue_height_m", ue_height_m),
        NR_DBL("indoor_fraction", indoor_fraction),
        NR_DBL("min_dist_m", min_dist_m),
        {"speeds_kmh", [](Config& c, const std::string& v) { c.speeds_kmh = parse_list(v); }},
        NR_BOOL("channel.fading", fading),
        NR_BOOL("channel.shadowing", shadowing),
        NR_BOOL("channel.interference", interference),
        NR_DBL("channel.delay_spread_ns", delay_spread_ns),
        NR_DBL("channel.fixed_sinr_db", fixed_sinr_db),
        NR_DBL("channel.max_sinr_db", max_sinr_db),
        NR_DBL("traffic.voice", mix_voice),
        NR_DBL("traffic.video", mix_video),
        NR_DBL("traffic.ftp", mix_ftp),
        NR_DBL("traffic.full_buffer", mix_full_buffer),
        NR_DBL("voice.period_ms", voice_period_ms),
        NR_INT("voice.packet_bytes", voice_packet_bytes),
        NR_DBL("voice.budget_ms", voice_budget_ms),
        NR_DBL("video.min_mbps", video_min_mbps),
        NR_DBL("video.max_mbps", video_max_mbps),
        NR_INT("video.packet_bytes", video_packet_bytes),
        NR_DBL("video.budget_ms", video_budget_ms),
        NR_DBL("ftp.mean_file_mb", ftp_mean_file_mb),
        NR_DBL("ftp.sigma", ftp_sigma),
        NR_DBL("ftp.max_file_mb", ftp_max_file_mb),
        NR_DBL("ftp.arrival_rate_hz", ftp_rate_hz),
        NR_INT("buffer_packets", buffer_packets),
        NR_INT("cqi.table", cqi_table),
        NR_INT("cqi.period_slots", cqi_period_slots),
        NR_INT("cqi.delay_slots", cqi_delay_slots),
        NR_INT("cqi.subband_prbs", subband_prbs),
        NR_BOOL("la.olla", olla),
        NR_DBL("la.bler_target", bler_target),
        NR_DBL("la.olla_step_db", olla_step_db),
        NR_DBL("la.bler_slope", bler_slope),
        NR_INT("harq.processes", harq_processes),
        NR_INT("harq.max_tx", harq_max_tx),
        NR_INT("harq.k1_slots", k1_slots),
        NR_STR("harq.combining", harq_combining),
        NR_INT("sched.pdcch_max_ue", pdcch_max_ue),
        NR_DBL("sched.pf_window_slots", pf_window_slots),
        NR_DBL("sched.voice_urgent_frac", voice_urgent_frac),
        NR_INT("kpi.bler_window_slots", bler_window_slots),
        NR_INT("threads", threads),
    };
    return m;
}

#undef NR_INT
#undef NR_DBL
#undef NR_BOOL
#undef NR_STR

}  // namespace

std::vector<std::string> config_keys() {
    std::vector<std::string> k;
    for (const auto& [name, _] : setters()) k.push_back(name);
    return k;
}

void apply_override(Config& cfg, const std::string& key, const std::string& value) {
    const auto& m = setters();
    const auto it = m.find(trim(key));
    if (it == m.end()) throw std::runtime_error("unknown config key: " + key);
    try {
        it->second(cfg, value);
    } catch (const std::invalid_argument&) {
        throw std::runtime_error("bad value for " + key + ": " + value);
    }
}

void validate(const Config& c) {
    auto req = [](bool ok, const char* what) {
        if (!ok) throw std::runtime_error(std::string("invalid config: ") + what);
    };
    req(c.cells >= 1 && c.cells <= 3, "cells must be 1..3");
    req(c.ues_per_cell >= 1 && c.ues_per_cell <= 4000, "ues_per_cell must be 1..4000");
    req(c.duration_s > 0, "duration_s > 0");
    req(c.n_prb >= 1 && c.n_prb <= kMaxPrb, "n_prb must be 1..273");
    req(c.subband_prbs >= 1 && c.n_rbg() <= kMaxRbg, "too many subbands/RBGs (max 32)");
    req(c.cqi_table == 1 || c.cqi_table == 2, "cqi.table must be 1 or 2");
    req(c.cqi_period_slots >= 1 && c.cqi_delay_slots >= 0, "cqi period/delay");
    req(c.harq_processes >= 1 && c.harq_processes <= kMaxHarq, "harq.processes must be 1..16");
    req(c.harq_max_tx >= 1 && c.harq_max_tx <= 8, "harq.max_tx must be 1..8");
    req(c.k1_slots >= 1 && c.k1_slots <= 32, "harq.k1_slots must be 1..32");
    req(c.harq_combining == "chase" || c.harq_combining == "ir", "harq.combining chase|ir");
    req(c.pdcch_max_ue >= 1 && c.pdcch_max_ue <= kMaxAllocPerSlot, "sched.pdcch_max_ue 1..64");
    req(c.mix_voice >= 0 && c.mix_video >= 0 && c.mix_ftp >= 0 && c.mix_full_buffer >= 0 &&
            c.mix_voice + c.mix_video + c.mix_ftp + c.mix_full_buffer > 0,
        "traffic mix");
    req(c.bler_target > 0 && c.bler_target < 0.5, "la.bler_target in (0, 0.5)");
    req(c.pf_window_slots >= 1, "sched.pf_window_slots >= 1");
    req(!c.speeds_kmh.empty(), "speeds_kmh");
    for (double v : c.speeds_kmh) req(v >= 0 && v <= 500, "speed 0..500 km/h");
    req(c.buffer_packets >= 4, "buffer_packets >= 4");
    req(c.bler_window_slots >= 1, "kpi.bler_window_slots >= 1");
    req(c.video_min_mbps > 0 && c.video_max_mbps >= c.video_min_mbps, "video rates");
    req(c.voice_packet_bytes > 0 && c.video_packet_bytes > 0, "packet sizes");
}

Config load_config(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open config: " + path);
    Config cfg;
    std::vector<std::pair<int, std::string>> stack;  // (indent, key)
    std::string line;
    int lineno = 0;
    while (std::getline(f, line)) {
        ++lineno;
        const auto hash = line.find('#');
        if (hash != std::string::npos) line = line.substr(0, hash);
        if (trim(line).empty()) continue;
        int indent = 0;
        while (indent < int(line.size()) && line[indent] == ' ') ++indent;
        const std::string content = trim(line);
        const auto colon = content.find(':');
        if (colon == std::string::npos)
            throw std::runtime_error(path + ":" + std::to_string(lineno) + ": expected key: value");
        const std::string key = trim(content.substr(0, colon));
        const std::string val = trim(content.substr(colon + 1));
        while (!stack.empty() && stack.back().first >= indent) stack.pop_back();
        std::string full;
        for (const auto& s : stack) full += s.second + ".";
        full += key;
        if (val.empty()) {
            stack.emplace_back(indent, key);
        } else {
            try {
                apply_override(cfg, full, val);
            } catch (const std::exception& e) {
                throw std::runtime_error(path + ":" + std::to_string(lineno) + ": " + e.what());
            }
        }
    }
    validate(cfg);
    return cfg;
}

}  // namespace nrsim
