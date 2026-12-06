#pragma once
// Radio channel: 3GPP TR 38.901 UMa path loss + log-normal shadowing + O2I loss,
// time-correlated frequency-selective Rayleigh fading (tapped delay line, AR(1) Jakes),
// and per-subband SINR with inter-cell interference from up to 2 other sites.
#include <complex>
#include <cstdint>
#include <vector>

#include "nrsim/config.hpp"
#include "nrsim/rng.hpp"

namespace nrsim {

class Channel {
public:
    Channel(const Config& cfg, int cell, int n_ue, const std::vector<float>& speed_kmh, Rng& rng);

    // Advance fading to `slot` (only UEs whose update is due) and refresh their SINR.
    void step(uint64_t slot, Rng& rng);

    int n_sb() const { return n_sb_; }
    // Current per-subband SINR (linear) seen by UE u.
    const float* sinr(int u) const { return &sinr_[size_t(u) * n_sb_]; }
    float geometry_db(int u) const;  // wideband S / (I + N) without fast fading
    float distance_m(int u) const { return dist_[u]; }
    int update_period(int u) const { return int(period_[u]); }

    // TR 38.901 Table 7.4.1-1 UMa, valid for d2D < d'BP (always true for ISD 500 m).
    static double pathloss_uma_db(double d3d, double fc_ghz, double h_ut, bool los);
    static double los_prob_uma(double d2d);
    // Bessel J0 (power series), used for the AR(1) Jakes correlation.
    static double bessel_j0(double x);

private:
    void recompute(int u);

    int n_ue_ = 0;
    int n_sb_ = 0;
    int L_ = 0;
    bool fading_ = true;
    std::vector<float> geom_lin_;                 // S/(I+N) per UE
    std::vector<float> sinr_;                     // [u * n_sb + sb]
    std::vector<float> dist_;
    std::vector<std::complex<float>> taps_;       // [u * L + l], unit-power gains
    std::vector<std::complex<float>> phasor_;     // [sb * L + l] = sqrt(p_l) e^{-j2pi f tau}
    std::vector<float> rho_;                      // AR(1) coefficient per UE
    std::vector<float> innov_;                    // sqrt(1 - rho^2)
    std::vector<uint32_t> period_;                // fading update period (slots)
};

}  // namespace nrsim
