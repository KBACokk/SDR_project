#include "time_sync.hpp"
#include <cmath>
#include <algorithm>

std::vector<size_t> gardner_ted_indices(const std::vector<float>& in_i,
                                        const std::vector<float>& in_q,
                                        size_t sps,
                                        double BnTs,
                                        double Kp)
{
    std::vector<size_t> indices;
    if (in_i.empty() || in_i.size() != in_q.size() || sps < 2) {
        return indices;
    }

    const double zeta = std::sqrt(2.0) / 2.0;
    const double theta = (BnTs / static_cast<double>(sps)) / (zeta + (0.25 / zeta));
    const double denom = (1.0 + 2.0 * zeta * theta + theta * theta) * Kp;
    const double K1 = -4.0 * zeta * theta / denom;
    const double K2 = -4.0 * (theta * theta) / denom;

    double p1 = 0.0;
    double p2 = 0.0;
    int tau = 0;
    const int isps = static_cast<int>(sps);
    const int half_sps = isps / 2;
    const int n_samples = static_cast<int>(in_i.size());

    indices.reserve(n_samples / isps);

    for (int i = 0; i + isps + tau < n_samples; i += isps) {
        int idx_curr = i + isps + tau;
        int idx_prev = i + tau;
        int idx_mid  = i + half_sps + tau;

        if (idx_curr >= n_samples || idx_prev < 0 || idx_mid < 0) {
            break;
        }

        double diff_i = static_cast<double>(in_i[idx_curr] - in_i[idx_prev]);
        double diff_q = static_cast<double>(in_q[idx_curr] - in_q[idx_prev]);
        double err = diff_i * in_i[idx_mid] + diff_q * in_q[idx_mid];

        p1 = err * K1;
        p2 = p2 + p1 + err * K2;

        if (p2 > 1.0)  p2 -= 1.0;
        if (p2 < -1.0) p2 += 1.0;

        tau = static_cast<int>(std::round(p2 * isps));
        tau = std::clamp(tau, -half_sps, half_sps);

        int sample_idx = i + isps + tau;
        if (sample_idx >= 0 && sample_idx < n_samples) {
            indices.push_back(static_cast<size_t>(sample_idx));
        }
    }

    return indices;
}

void clock_recovery_mueller_muller(const std::vector<float>& in_i,
                                   const std::vector<float>& in_q,
                                   std::vector<float>& out_i,
                                   std::vector<float>& out_q,
                                   double sps,
                                   double gain)
{
    size_t n = std::min(in_i.size(), in_q.size());
    if (n < 8 || sps <= 0.0) return;

    double mu = 0.01;
    size_t i_in = 0;

    std::vector<float> hist_i;
    std::vector<float> hist_q;
    std::vector<float> rail_i;
    std::vector<float> rail_q;

    hist_i.reserve(n / static_cast<size_t>(sps) + 10);
    hist_q.reserve(n / static_cast<size_t>(sps) + 10);
    rail_i.reserve(n / static_cast<size_t>(sps) + 10);
    rail_q.reserve(n / static_cast<size_t>(sps) + 10);

    while (i_in + static_cast<size_t>(sps) < n) {
        float cur_i = in_i[i_in];
        float cur_q = in_q[i_in];

        hist_i.push_back(cur_i);
        hist_q.push_back(cur_q);

        float r_i = (cur_i >= 0.0f) ? 1.0f : -1.0f;
        float r_q = (cur_q >= 0.0f) ? 1.0f : -1.0f;
        rail_i.push_back(r_i);
        rail_q.push_back(r_q);

        size_t k = hist_i.size() - 1;
        if (k >= 2) {
            float d_rail_i = rail_i[k] - rail_i[k - 2];
            float d_rail_q = rail_q[k] - rail_q[k - 2];
            float d_out_i  = hist_i[k] - hist_i[k - 2];
            float d_out_q  = hist_q[k] - hist_q[k - 2];

            float x_re = d_rail_i * hist_i[k - 1] + d_rail_q * hist_q[k - 1];
            float y_re = d_out_i * rail_i[k - 1] + d_out_q * rail_q[k - 1];

            double mm_val = static_cast<double>(y_re - x_re);
            mu += sps + gain * mm_val;
        } else {
            mu += sps;
        }

        size_t step = static_cast<size_t>(std::max(1.0, std::floor(mu)));
        i_in += step;
        mu -= std::floor(mu);
    }

    if (hist_i.size() > 2) {
        out_i.assign(hist_i.begin() + 2, hist_i.end());
        out_q.assign(hist_q.begin() + 2, hist_q.end());
    }
}

// ===========================================================================
// GardnerTimingRecovery (потоковая обработка с сохранением фазы между буферами)
// ===========================================================================

GardnerTimingRecovery::GardnerTimingRecovery(size_t sps, double BnTs, double Kp)
    : m_sps(sps), m_next_pos(static_cast<int>(sps))
{
    const double zeta = std::sqrt(2.0) / 2.0;
    const double theta = (BnTs / static_cast<double>(sps)) / (zeta + (0.25 / zeta));
    const double denom = (1.0 + 2.0 * zeta * theta + theta * theta) * Kp;
    m_K1 = -4.0 * zeta * theta / denom;
    m_K2 = -4.0 * (theta * theta) / denom;
}

void GardnerTimingRecovery::reset() {
    m_p1 = 0.0;
    m_p2 = 0.0;
    m_tau = 0;
    m_next_pos = static_cast<int>(m_sps);
    m_prev_i = 0.0f;
    m_prev_q = 0.0f;
    m_has_prev = false;
}

void GardnerTimingRecovery::process(const std::vector<float>& in_i,
                                    const std::vector<float>& in_q,
                                    double level,
                                    std::vector<float>& sym_i,
                                    std::vector<float>& sym_q)
{
    sym_i.clear();
    sym_q.clear();

    const int n = static_cast<int>(std::min(in_i.size(), in_q.size()));
    if (n <= 0 || m_sps < 2) return;

    const int isps = static_cast<int>(m_sps);
    const int half_sps = isps / 2;
    const double norm = std::max(level, 1.0);

    sym_i.reserve(n / m_sps + 1);
    sym_q.reserve(n / m_sps + 1);

    while (m_next_pos + m_tau < n) {
        const int idx_curr = m_next_pos + m_tau;
        const int idx_mid  = m_next_pos - half_sps + m_tau;

        if (idx_curr >= 0) {
            const float cur_i = in_i[idx_curr];
            const float cur_q = in_q[idx_curr];

            if (m_has_prev && idx_mid >= 0) {
                const double diff_i = static_cast<double>(cur_i - m_prev_i) / norm;
                const double diff_q = static_cast<double>(cur_q - m_prev_q) / norm;
                const double mid_i  = static_cast<double>(in_i[idx_mid]) / norm;
                const double mid_q  = static_cast<double>(in_q[idx_mid]) / norm;

                const double err = diff_i * mid_i + diff_q * mid_q;
                m_p1 = err * m_K1;
                m_p2 += m_p1 + err * m_K2;

                if (m_p2 > 1.0)  m_p2 -= 1.0;
                if (m_p2 < -1.0) m_p2 += 1.0;

                m_tau = std::clamp(static_cast<int>(std::round(m_p2 * isps)), -half_sps, half_sps);
            }

            sym_i.push_back(cur_i);
            sym_q.push_back(cur_q);
            m_prev_i = cur_i;
            m_prev_q = cur_q;
            m_has_prev = true;
        }

        m_next_pos += isps;
    }

    m_next_pos -= n;
}

// ===========================================================================
// MuellerMullerRecovery (потоковая обработка с сохранением дробной фазы)
// ===========================================================================

static std::complex<float> slicer_qpsk(std::complex<float> sample) {
    return {sample.real() >= 0.0f ? 1.0f : -1.0f,
            sample.imag() >= 0.0f ? 1.0f : -1.0f};
}

MuellerMullerRecovery::MuellerMullerRecovery(size_t sps, double gain)
    : m_sps(sps), m_gain(gain)
{}

void MuellerMullerRecovery::reset() {
    m_next_sample = 0.0;
    m_previous = {};
    m_older = {};
    m_history = 0;
}

void MuellerMullerRecovery::process(const std::vector<float>& in_i,
                                    const std::vector<float>& in_q,
                                    double level,
                                    std::vector<float>& sym_i,
                                    std::vector<float>& sym_q)
{
    sym_i.clear();
    sym_q.clear();

    const size_t n = std::min(in_i.size(), in_q.size());
    if (n == 0 || m_sps == 0) return;

    const float norm = static_cast<float>(std::max(level, 1.0));
    sym_i.reserve(n / m_sps + 1);
    sym_q.reserve(n / m_sps + 1);

    while (m_next_sample < static_cast<double>(n)) {
        const size_t idx = static_cast<size_t>(m_next_sample);
        const std::complex<float> sample(in_i[idx], in_q[idx]);
        const std::complex<float> current = sample / norm;

        sym_i.push_back(sample.real());
        sym_q.push_back(sample.imag());

        double error = 0.0;
        if (m_history == 2) {
            const auto x = (slicer_qpsk(current) - slicer_qpsk(m_older)) * std::conj(m_previous);
            const auto y = (current - m_older) * std::conj(slicer_qpsk(m_previous));
            error = static_cast<double>((y - x).real());
        } else {
            ++m_history;
        }

        m_older = m_previous;
        m_previous = current;
        m_next_sample += static_cast<double>(m_sps) + std::clamp(m_gain * error, -0.5, 0.5);
    }

    m_next_sample -= static_cast<double>(n);
}
