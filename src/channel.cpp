#include "nrsim/channel.hpp"

#include <algorithm>
#include <cmath>

#include "nrsim/types.hpp"

namespace nrsim {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kC = 299792458.0;

struct Site {
    double x, y;
};

std::vector<Site> sites(int cells, double isd) {
    const Site all[3] = {{0.0, 0.0}, {isd, 0.0}, {isd / 2.0, isd * std::sqrt(3.0) / 2.0}};
    return std::vector<Site>(all, all + cells);
}

// TR 38.901 7.4.3.1 low-loss O2I building penetration (glass + concrete), in dB.
double o2i_wall_db(double fc_ghz) {
    const double l_glass = 2.0 + 0.2 * fc_ghz;
    const double l_concrete = 5.0 + 4.0 * fc_ghz;
    return 5.0 - 10.0 * std::log10(0.3 * std::pow(10.0, -l_glass / 10.0) +
                                   0.7 * std::pow(10.0, -l_concrete / 10.0));
}

}  // namespace

double Channel::bessel_j0(double x) {
    // sum_k (-1)^k (x/2)^{2k} / (k!)^2 ; fine for |x| < ~10
    const double q = (x / 2.0) * (x / 2.0);
    double term = 1.0, sum = 1.0;
    for (int k = 1; k < 40; ++k) {
        term *= -q / (double(k) * double(k));
        sum += term;
        if (std::fabs(term) < 1e-17) break;
    }
    return sum;
}

double Channel::los_prob_uma(double d2d) {
    if (d2d <= 18.0) return 1.0;
    return 18.0 / d2d + std::exp(-d2d / 63.0) * (1.0 - 18.0 / d2d);
}

double Channel::pathloss_uma_db(double d3d, double fc_ghz, double h_ut, bool los) {
    const double pl_los = 28.0 + 22.0 * std::log10(d3d) + 20.0 * std::log10(fc_ghz);
    if (los) return pl_los;
    const double pl_nlos =
        13.54 + 39.08 * std::log10(d3d) + 20.0 * std::log10(fc_ghz) - 0.6 * (h_ut - 1.5);
    return std::max(pl_los, pl_nlos);
}

Channel::Channel(const Config& cfg, int cell, int n_ue, const std::vector<float>& speed_kmh,
                 Rng& rng)
    : n_ue_(n_ue), n_sb_(cfg.n_rbg()), fading_(cfg.fading) {
    // Tapped delay line: exponential power delay profile, fixed delays scaled by DS.
    const double rel_delay[] = {0.0, 0.17, 0.5, 1.03, 1.73, 3.0};
    L_ = 6;
    const double ds = cfg.delay_spread_ns * 1e-9;
    std::vector<double> p(L_);
    double ptot = 0.0;
    for (int l = 0; l < L_; ++l) ptot += (p[l] = std::exp(-rel_delay[l]));
    phasor_.resize(size_t(n_sb_) * L_);
    for (int sb = 0; sb < n_sb_; ++sb) {
        const int first = sb * cfg.subband_prbs;
        const int n = std::min(cfg.subband_prbs, cfg.n_prb - first);
        const double f = (first + n / 2.0) * kSubcarriersPerPrb * kScsHz;  // Hz from band edge
        for (int l = 0; l < L_; ++l) {
            const double tau = rel_delay[l] * ds;
            const double amp = std::sqrt(p[l] / ptot);
            phasor_[size_t(sb) * L_ + l] = std::complex<float>(
                float(amp * std::cos(-2 * kPi * f * tau)), float(amp * std::sin(-2 * kPi * f * tau)));
        }
    }

    const auto site = sites(cfg.cells, cfg.isd_m);
    const double r_max = cfg.isd_m / std::sqrt(3.0);
    const double prb_bw = kSubcarriersPerPrb * kScsHz;
    const double ptx_prb_dbm = cfg.tx_power_dbm - 10.0 * std::log10(cfg.n_prb);
    const double noise_dbm = -174.0 + 10.0 * std::log10(prb_bw) + cfg.noise_figure_db;
    const double noise_mw = std::pow(10.0, noise_dbm / 10.0);
    const double wall_db = o2i_wall_db(cfg.carrier_ghz);
    const double lambda = kC / (cfg.carrier_ghz * 1e9);

    geom_lin_.resize(n_ue);
    dist_.resize(n_ue);
    sinr_.assign(size_t(n_ue) * n_sb_, 1.0f);
    taps_.resize(size_t(n_ue) * L_);
    rho_.resize(n_ue);
    innov_.resize(n_ue);
    period_.resize(n_ue);

    for (int u = 0; u < n_ue; ++u) {
        // Drop in a disc around the serving site; keep the drop only if this site is the
        // strongest server (best-RSRP association), so every UE is attached sensibly.
        double s_mw = 0.0, i_mw = 0.0;
        for (int attempt = 0; attempt < 1000; ++attempt) {
            const double rmin = cfg.min_dist_m;
            const double r = std::sqrt(rng.uniform() * (r_max * r_max - rmin * rmin) + rmin * rmin);
            const double th = 2.0 * kPi * rng.uniform();
            const double x = site[cell].x + r * std::cos(th);
            const double y = site[cell].y + r * std::sin(th);
            const bool indoor = rng.uniform() < cfg.indoor_fraction;
            double o2i = 0.0;
            if (indoor)
                o2i = wall_db + 0.5 * 25.0 * rng.uniform() + (cfg.shadowing ? 4.4 * rng.normal() : 0.0);
            s_mw = 0.0;
            i_mw = 0.0;
            double strongest_other = 0.0;
            for (int c = 0; c < int(site.size()); ++c) {
                const double d2d = std::max(1.0, std::hypot(x - site[c].x, y - site[c].y));
                const double dh = cfg.bs_height_m - cfg.ue_height_m;
                const double d3d = std::sqrt(d2d * d2d + dh * dh);
                const bool los = rng.uniform() < los_prob_uma(d2d);
                const double pl = pathloss_uma_db(d3d, cfg.carrier_ghz, cfg.ue_height_m, los);
                const double sf = cfg.shadowing ? (los ? 4.0 : 6.0) * rng.normal() : 0.0;
                const double rx_dbm = ptx_prb_dbm + cfg.bs_gain_dbi - pl - sf - o2i;
                const double mw = std::pow(10.0, rx_dbm / 10.0);
                if (c == cell) {
                    s_mw = mw;
                    dist_[u] = float(d2d);
                } else {
                    strongest_other = std::max(strongest_other, mw);
                    if (cfg.interference) i_mw += mw;
                }
            }
            if (s_mw >= strongest_other) break;
        }
        // Transmitter EVM / receiver impairments cap the usable SINR.
        const double cap_lin = std::pow(10.0, cfg.max_sinr_db / 10.0);
        double g = 1.0 / (1.0 / (s_mw / (i_mw + noise_mw)) + 1.0 / cap_lin);
        if (!std::isnan(cfg.fixed_sinr_db)) g = std::pow(10.0, cfg.fixed_sinr_db / 10.0);
        geom_lin_[u] = float(g);

        // Fading: max Doppler, update period ~ coherence time / 10, AR(1) coefficient J0.
        const double v = speed_kmh[u] / 3.6;
        const double fd = v / lambda;
        uint32_t per = 20;
        if (fd > 0.0) {
            const double tc = 0.423 / fd;
            per = uint32_t(std::clamp(std::floor(0.1 * tc / kSlotSec), 1.0, 20.0));
        }
        period_[u] = per;
        const double rho = std::clamp(bessel_j0(2.0 * kPi * fd * per * kSlotSec), 0.0, 1.0);
        rho_[u] = float(rho);
        innov_[u] = float(std::sqrt(1.0 - rho * rho));
        for (int l = 0; l < L_; ++l)
            taps_[size_t(u) * L_ + l] = std::complex<float>(float(rng.normal() * std::sqrt(0.5)),
                                                            float(rng.normal() * std::sqrt(0.5)));
        recompute(u);
    }
}

void Channel::recompute(int u) {
    float* out = &sinr_[size_t(u) * n_sb_];
    const float g = geom_lin_[u];
    if (!fading_) {
        for (int sb = 0; sb < n_sb_; ++sb) out[sb] = g;
        return;
    }
    const std::complex<float>* a = &taps_[size_t(u) * L_];
    for (int sb = 0; sb < n_sb_; ++sb) {
        const std::complex<float>* ph = &phasor_[size_t(sb) * L_];
        float re = 0.0f, im = 0.0f;
        for (int l = 0; l < L_; ++l) {
            re += a[l].real() * ph[l].real() - a[l].imag() * ph[l].imag();
            im += a[l].real() * ph[l].imag() + a[l].imag() * ph[l].real();
        }
        out[sb] = g * (re * re + im * im);
    }
}

void Channel::step(uint64_t slot, Rng& rng) {
    if (!fading_) return;
    const float s = float(std::sqrt(0.5));
    for (int u = 0; u < n_ue_; ++u) {
        if ((slot + uint64_t(u)) % period_[u] != 0) continue;
        std::complex<float>* a = &taps_[size_t(u) * L_];
        const float rho = rho_[u], inn = innov_[u] * s;
        for (int l = 0; l < L_; ++l) {
            const float wr = float(rng.normal()), wi = float(rng.normal());
            a[l] = std::complex<float>(rho * a[l].real() + inn * wr, rho * a[l].imag() + inn * wi);
        }
        recompute(u);
    }
}

float Channel::geometry_db(int u) const { return 10.0f * std::log10(geom_lin_[u]); }

}  // namespace nrsim
