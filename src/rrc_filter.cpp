#include "rrc_filter.hpp"
#include <cmath>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

RrcFilter::RrcFilter() {
    m_taps.resize(RRC_TAPS, 0.0f);
    m_hist_i.resize(RRC_TAPS, 0.0f);
    m_hist_q.resize(RRC_TAPS, 0.0f);
    init_taps();
}

void RrcFilter::reset() {
    std::fill(m_hist_i.begin(), m_hist_i.end(), 0.0f);
    std::fill(m_hist_q.begin(), m_hist_q.end(), 0.0f);
    m_pos = 0;
}

void RrcFilter::init_taps() {
    const double beta   = RRC_BETA;
    const int    center = static_cast<int>(RRC_SPAN * SPS);

    for (size_t k = 0; k < RRC_TAPS; ++k) {
        double t = static_cast<double>(static_cast<int>(k) - center) / static_cast<double>(SPS);
        double h;

        if (std::abs(t) < 1e-9) {
            h = 1.0 - beta + 4.0 * beta / M_PI;
        } else if (std::abs(std::abs(t) - 1.0 / (4.0 * beta)) < 1e-6) {
            h = beta / std::sqrt(2.0) *
                ((1.0 + 2.0 / M_PI) * std::sin(M_PI / (4.0 * beta)) +
                 (1.0 - 2.0 / M_PI) * std::cos(M_PI / (4.0 * beta)));
        } else {
            double den = M_PI * t * (1.0 - (4.0 * beta * t) * (4.0 * beta * t));
            h = (std::sin(M_PI * t * (1.0 - beta)) +
                 4.0 * beta * t * std::cos(M_PI * t * (1.0 + beta))) / den;
        }
        m_taps[k] = static_cast<float>(h);
    }

    double energy = 0.0;
    for (float tap : m_taps) {
        energy += static_cast<double>(tap) * static_cast<double>(tap);
    }
    energy = std::sqrt(energy);

    for (float& tap : m_taps) {
        tap = static_cast<float>(static_cast<double>(tap) / energy);
    }
}

void RrcFilter::push(float in_i, float in_q, float& out_i, float& out_q) {
    size_t idx = m_pos;
    m_hist_i[idx] = in_i;
    m_hist_q[idx] = in_q;

    float acc_i = 0.0f;
    float acc_q = 0.0f;

    for (size_t k = 0; k < RRC_TAPS; ++k) {
        acc_i += m_taps[k] * m_hist_i[idx];
        acc_q += m_taps[k] * m_hist_q[idx];
        idx = (idx == 0) ? (RRC_TAPS - 1) : (idx - 1);
    }

    m_pos = (m_pos + 1 == RRC_TAPS) ? 0 : (m_pos + 1);

    out_i = acc_i;
    out_q = acc_q;
}
