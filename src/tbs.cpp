// Transport block size, TS 38.214 section 5.1.3.2.
#include <algorithm>
#include <cmath>

#include "nrsim/link_adaptation.hpp"

namespace nrsim {

uint32_t tbs_38214(int n_prb, int qm, double r, int n_symb_sh, int n_dmrs_prb, int n_oh,
                   int layers) {
    if (n_prb <= 0 || qm <= 0 || r <= 0.0) return 0;
    // Step 1: number of REs
    const int nre_prime = 12 * n_symb_sh - n_dmrs_prb - n_oh;
    const int nre = std::min(156, nre_prime) * n_prb;
    // Step 2: intermediate number of information bits
    const double ninfo = double(nre) * r * double(qm) * double(layers);
    if (ninfo <= 0.0) return 0;

    if (ninfo <= 3824.0) {
        // Step 3: quantise and look up Table 5.1.3.2-1
        const int n = std::max(3, int(std::floor(std::log2(ninfo))) - 6);
        const double p = std::ldexp(1.0, n);
        const double nq = std::max(24.0, p * std::floor(ninfo / p));
        for (uint16_t t : tables::kTbsTable)
            if (double(t) >= nq) return t;
        return tables::kTbsTable.back();
    }

    // Step 4: large TBS
    const int n = int(std::floor(std::log2(ninfo - 24.0))) - 5;
    const double p = std::ldexp(1.0, n);
    const double nq = std::max(3840.0, p * std::round((ninfo - 24.0) / p));
    double c;
    if (r <= 0.25) {
        c = std::ceil((nq + 24.0) / 3816.0);
    } else if (nq > 8424.0) {
        c = std::ceil((nq + 24.0) / 8424.0);
    } else {
        c = 1.0;
    }
    return uint32_t(8.0 * c * std::ceil((nq + 24.0) / (8.0 * c)) - 24.0);
}

}  // namespace nrsim
