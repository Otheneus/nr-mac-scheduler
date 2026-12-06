#pragma once
#include <cmath>
#include <string>
#include <vector>

#include "nrsim/types.hpp"

namespace nrsim {

// Scenario configuration. Every field has a YAML key (see config.cpp / configs/*.yaml)
// and can be overridden from the command line with --set key=value.
struct Config {
    // Deployment
    int cells = 1;                 // 1..3 sites, one cell each, ISD apart
    int ues_per_cell = 100;
    double duration_s = 10.0;
    double carrier_ghz = 3.5;
    int n_prb = kMaxPrb;           // 273 PRBs = 100 MHz at 30 kHz
    double isd_m = 500.0;
    double tx_power_dbm = 49.0;
    double bs_gain_dbi = 8.0;
    double noise_figure_db = 7.0;
    double bs_height_m = 25.0;
    double ue_height_m = 1.5;
    double indoor_fraction = 0.8;
    double min_dist_m = 35.0;
    std::vector<double> speeds_kmh{3.0};

    // Channel
    bool fading = true;
    bool shadowing = true;
    bool interference = true;
    double delay_spread_ns = 300.0;
    double fixed_sinr_db = NAN;    // if set: every UE gets this wideband SINR (tests)
    double max_sinr_db = 30.0;     // EVM / impairment ceiling

    // Traffic mix (fractions of UEs, normalised)
    double mix_voice = 0.0;
    double mix_video = 0.0;
    double mix_ftp = 0.0;
    double mix_full_buffer = 1.0;
    double voice_period_ms = 20.0;
    int voice_packet_bytes = 60;
    double voice_budget_ms = 100.0;   // 5QI 1 packet delay budget
    double video_min_mbps = 2.0;
    double video_max_mbps = 8.0;
    int video_packet_bytes = 1500;
    double video_budget_ms = 150.0;   // 5QI 2
    double ftp_mean_file_mb = 0.5;
    double ftp_sigma = 0.8;           // log-normal shape
    double ftp_max_file_mb = 5.0;
    double ftp_rate_hz = 0.5;         // file arrivals per second per UE
    int buffer_packets = 1024;

    // CSI / link adaptation
    int cqi_table = 2;                // 1 = 64QAM, 2 = 256QAM
    int cqi_period_slots = 10;
    int cqi_delay_slots = 4;
    int subband_prbs = 16;            // = RBG size for 273 PRBs (config 1)
    bool olla = true;
    double bler_target = 0.1;
    double olla_step_db = 0.5;        // step down on NACK; step up = step*t/(1-t)
    double bler_slope = 3.0;          // sigmoid slope per dB

    // HARQ
    int harq_processes = 16;
    int harq_max_tx = 4;
    int k1_slots = 4;                 // PDSCH -> HARQ-ACK delay
    std::string harq_combining = "chase";  // chase | ir

    // Scheduler
    int pdcch_max_ue = 16;            // DCIs per slot (control channel budget)
    double pf_window_slots = 100.0;   // EWMA time constant
    double voice_urgent_frac = 0.5;   // QoS-PF: voice is urgent above this part of the budget

    // KPI
    int bler_window_slots = 200;
    int threads = 0;                  // 0 = one thread per cell

    long n_slots() const { return std::lround(duration_s / kSlotSec); }
    int n_rbg() const { return (n_prb + subband_prbs - 1) / subband_prbs; }
};

Config load_config(const std::string& path);
void apply_override(Config& cfg, const std::string& key, const std::string& value);
void validate(const Config& cfg);
std::vector<std::string> config_keys();

}  // namespace nrsim
