#include "freq_sync.hpp"
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

CostasLoop::CostasLoop(double loop_bw, ModType mod)
    : m_mod(mod)
{
    double zeta = std::sqrt(2.0) / 2.0;
    double denom = 1.0 + 2.0 * zeta * loop_bw + loop_bw * loop_bw;
    m_alpha = (4.0 * zeta * loop_bw) / denom;
    m_beta  = (4.0 * loop_bw * loop_bw) / denom;
}

void CostasLoop::reset() {
    m_phase = 0.0;
    m_freq = 0.0;
}

void CostasLoop::push(float in_i, float in_q, float& out_i, float& out_q) {
    double c = std::cos(m_phase);
    double s = std::sin(m_phase);

    out_i = static_cast<float>(in_i * c + in_q * s);
    out_q = static_cast<float>(-in_i * s + in_q * c);

    double error = 0.0;
    if (m_mod == ModType::QPSK) {
        double sgn_i = (out_i >= 0.0f) ? 1.0 : -1.0;
        double sgn_q = (out_q >= 0.0f) ? 1.0 : -1.0;
        error = sgn_i * out_q - sgn_q * out_i;
    } else {
        error = static_cast<double>(out_i) * static_cast<double>(out_q);
    }

    double mag = std::hypot(out_i, out_q);
    if (mag > 1e-4) {
        error /= mag;
    } else {
        error = 0.0;
    }

    m_freq += m_beta * error;
    m_phase = std::remainder(m_phase + m_freq + m_alpha * error, 2.0 * M_PI);
}

void CostasLoop::process(const std::vector<float>& in_i,
                         const std::vector<float>& in_q,
                         std::vector<float>& out_i,
                         std::vector<float>& out_q)
{
    size_t n = std::min(in_i.size(), in_q.size());
    out_i.resize(n);
    out_q.resize(n);

    for (size_t i = 0; i < n; ++i) {
        push(in_i[i], in_q[i], out_i[i], out_q[i]);
    }
}

int find_barker11_sync(const std::vector<float>& sym_i, 
                       const std::vector<float>& sym_q, 
                       float threshold)
{
    static const float barker[11] = {
        1.0f, 1.0f, 1.0f, -1.0f, -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, -1.0f
    };

    size_t n = std::min(sym_i.size(), sym_q.size());
    if (n < 11) return -1;

    int best_idx = -1;
    float max_corr = 0.0f;

    for (size_t i = 0; i + 11 <= n; ++i) {
        float corr_i = 0.0f;
        float corr_q = 0.0f;
        for (size_t k = 0; k < 11; ++k) {
            corr_i += sym_i[i + k] * barker[k];
            corr_q += sym_q[i + k] * barker[k];
        }
        float corr_mag = std::sqrt(corr_i * corr_i + corr_q * corr_q);
        if (corr_mag > max_corr && corr_mag >= threshold) {
            max_corr = corr_mag;
            best_idx = static_cast<int>(i);
        }
    }

    return best_idx;
}
