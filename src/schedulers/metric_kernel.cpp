// Per-UE best scheduling metric over all subbands.
//   best[u] = max_sb  se_lut[ idx(known_db[sb][u] + olla[u]) ]  *  w[u]
// known_db is stored [sb][u] (UE-contiguous), so one AVX2 step handles 8 UEs.
// The scalar path performs the same float operations in the same order, so both paths
// give bit-identical results (built with -ffp-contract=off).
#include "common.hpp"

#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#define NRSIM_X86 1
#endif

namespace nrsim::sched {

namespace {

void best_metric_scalar(const SchedInput& in, const float* w, float* best) {
    const float* lut = in.lt->se_lut;
    for (int u = 0; u < in.n_pad; ++u) {
        const float o = in.olla_db[u];
        float m = 0.0f;
        for (int sb = 0; sb < in.n_rbg; ++sb) {
            const float x = in.known_db[size_t(sb) * in.n_pad + u] + o;
            float t = (x - LinkTables::kLutMinDb) * LinkTables::kLutInvStep;
            t = t < 0.0f ? 0.0f : t;
            t = t > float(LinkTables::kLutSize - 1) ? float(LinkTables::kLutSize - 1) : t;
            const float se = lut[int(t)];
            m = se > m ? se : m;
        }
        best[u] = m * w[u];
    }
}

#ifdef NRSIM_X86
__attribute__((target("avx2"))) void best_metric_avx2(const SchedInput& in, const float* w,
                                                      float* best) {
    const float* lut = in.lt->se_lut;
    const __m256 vmin = _mm256_set1_ps(LinkTables::kLutMinDb);
    const __m256 vinv = _mm256_set1_ps(LinkTables::kLutInvStep);
    const __m256 vzero = _mm256_setzero_ps();
    const __m256 vtop = _mm256_set1_ps(float(LinkTables::kLutSize - 1));
    for (int u = 0; u < in.n_pad; u += 8) {
        const __m256 o = _mm256_loadu_ps(in.olla_db + u);
        __m256 m = vzero;
        for (int sb = 0; sb < in.n_rbg; ++sb) {
            const __m256 x = _mm256_add_ps(_mm256_loadu_ps(in.known_db + size_t(sb) * in.n_pad + u), o);
            __m256 t = _mm256_mul_ps(_mm256_sub_ps(x, vmin), vinv);
            t = _mm256_min_ps(_mm256_max_ps(t, vzero), vtop);
            const __m256 se = _mm256_i32gather_ps(lut, _mm256_cvttps_epi32(t), 4);
            m = _mm256_max_ps(se, m);
        }
        _mm256_storeu_ps(best + u, _mm256_mul_ps(m, _mm256_loadu_ps(w + u)));
    }
}
#endif

}  // namespace

bool cpu_has_avx2() {
#ifdef NRSIM_X86
    static const bool ok = __builtin_cpu_supports("avx2");
    return ok;
#else
    return false;
#endif
}

void best_metric(const SchedInput& in, const float* w, float* best, bool use_avx2) {
#ifdef NRSIM_X86
    if (use_avx2 && cpu_has_avx2() && (in.n_pad % 8) == 0) {
        best_metric_avx2(in, w, best);
        return;
    }
#endif
    (void)use_avx2;
    best_metric_scalar(in, w, best);
}

}  // namespace nrsim::sched
