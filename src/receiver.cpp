#include "receiver.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <algorithm>

Receiver::Receiver(ModType modulation)
    : m_gardner(SPS, 0.05, 0.02),
      m_mueller(SPS, 0.01),
      m_costas(0.02, modulation)
{
    m_energy.resize(SPS, 0.0);
    m_energy2.resize(SPS, 0.0);
    m_cnt.resize(SPS, 0);
    m_symbols_i.reserve(RX_SYMBOL_BUF_SIZE);
    m_symbols_q.reserve(RX_SYMBOL_BUF_SIZE);
}

void Receiver::reset() {
    m_filter.reset();
    m_gardner.reset();
    m_mueller.reset();
    m_costas.reset();
    m_noise = 20.0;
    m_burst_active = false;
    m_phase = 0;
    std::fill(m_energy.begin(), m_energy.end(), 0.0);
    std::fill(m_energy2.begin(), m_energy2.end(), 0.0);
    std::fill(m_cnt.begin(), m_cnt.end(), 0);
    m_symbols_i.clear();
    m_symbols_q.clear();
}

static inline int16_t clamp_i16(float v) {
    return static_cast<int16_t>(std::lround(std::clamp(v, -32768.0f, 32767.0f)));
}

RxEvent Receiver::process(const std::vector<int16_t>& rx_buffer, double& level_out) {
    const size_t rx_mtu = rx_buffer.size() / 2;
    if (rx_mtu == 0) {
        level_out = 0.0;
        return RxEvent::NONE;
    }

    std::vector<float> filt_i(rx_mtu, 0.0f);
    std::vector<float> filt_q(rx_mtu, 0.0f);

    double mag_sum = 0.0;
    const size_t start_phase = m_phase;
    size_t ph = m_phase;

    for (size_t n = 0; n < rx_mtu; ++n) {
        float y_i = 0.0f, y_q = 0.0f;
        m_filter.push(static_cast<float>(rx_buffer[2 * n]),
                      static_cast<float>(rx_buffer[2 * n + 1]),
                      y_i, y_q);

        filt_i[n] = y_i;
        filt_q[n] = y_q;

        const double mag2 = static_cast<double>(y_i) * y_i + static_cast<double>(y_q) * y_q;
        mag_sum += std::sqrt(mag2);

        m_energy[ph]  += mag2;
        m_energy2[ph] += mag2 * mag2;
        m_cnt[ph]++;

        ph = (ph + 1 == SPS) ? 0 : ph + 1;
    }
    m_phase = ph;

    if (m_cnt[0] > 10000) {
        for (size_t p = 0; p < SPS; ++p) {
            m_energy[p] *= 0.5;
            m_energy2[p] *= 0.5;
            m_cnt[p] /= 2;
        }
    }

    const double level = mag_sum / static_cast<double>(rx_mtu);
    level_out = level;

    const double threshold = std::max(RX_MIN_LEVEL, m_noise * RX_DETECT_RATIO);
    const bool active = (level > threshold);
    RxEvent ev = RxEvent::NONE;

    if (active && !m_burst_active) {
        m_burst_active = true;
        m_symbols_i.clear();
        m_symbols_q.clear();
        m_gardner.reset();
        m_mueller.reset();
        m_costas.reset();
        ev = RxEvent::BURST_START;

        std::fill(m_energy.begin(), m_energy.end(), 0.0);
        std::fill(m_energy2.begin(), m_energy2.end(), 0.0);
        std::fill(m_cnt.begin(), m_cnt.end(), 0);
    } else if (active && m_burst_active) {
        ev = RxEvent::BURST_ACTIVE;
    } else if (!active && m_burst_active) {
        m_burst_active = false;
        ev = RxEvent::BURST_END;
    }

    if (!m_burst_active) {
        m_noise = m_noise * 0.9 + level * 0.1;
    }

    if (active) {
        std::vector<float> sym_raw_i;
        std::vector<float> sym_raw_q;

        if (m_sync_method == SymbolSyncMethod::GARDNER_TED) {
            m_gardner.process(filt_i, filt_q, level, sym_raw_i, sym_raw_q);
        } else if (m_sync_method == SymbolSyncMethod::MUELLER_MULLER) {
            m_mueller.process(filt_i, filt_q, level, sym_raw_i, sym_raw_q);
        } else {
            size_t best = 0;
            double best_val = -1.0;
            for (size_t p = 0; p < SPS; ++p) {
                if (!m_cnt[p]) continue;
                const double mean  = m_energy[p] / static_cast<double>(m_cnt[p]);
                const double mean2 = m_energy2[p] / static_cast<double>(m_cnt[p]);
                const double var   = mean2 - mean * mean;
                if (best_val < 0.0 || var < best_val) {
                    best_val = var;
                    best = p;
                }
            }

            size_t cur_ph = start_phase;
            for (size_t n = 0; n < rx_mtu; ++n) {
                if (cur_ph == best) {
                    sym_raw_i.push_back(filt_i[n]);
                    sym_raw_q.push_back(filt_q[n]);
                }
                cur_ph = (cur_ph + 1 == SPS) ? 0 : cur_ph + 1;
            }
        }

        const size_t nsym = std::min(sym_raw_i.size(), sym_raw_q.size());
        for (size_t k = 0; k < nsym && m_symbols_i.size() < RX_SYMBOL_BUF_SIZE; ++k) {
            float out_i = sym_raw_i[k];
            float out_q = sym_raw_q[k];

            if (m_costas_enabled) {
                m_costas.push(sym_raw_i[k], sym_raw_q[k], out_i, out_q);
            }

            m_symbols_i.push_back(clamp_i16(out_i));
            m_symbols_q.push_back(clamp_i16(out_q));
        }
    }

    return ev;
}

void Receiver::save_header(const std::string& filepath) const {
    std::ofstream ofs(filepath);
    if (!ofs.is_open()) {
        std::cerr << "Receiver::save_header: ошибка открытия " << filepath << "\n";
        return;
    }

    const size_t count = m_symbols_i.size();
    ofs << "// Символьные отсчёты после согласованного фильтра и синхронизации\n";
    ofs << "// Алгоритмы: RRC + Gardner TED / Mueller-Muller + Costas Loop\n";
    ofs << "#ifndef TEST_RX_H\n#define TEST_RX_H\n\n#include <stdint.h>\n\n";
    ofs << "#define RX_SYMBOL_COUNT " << count << "\n\n";

    ofs << "const int16_t rx_symbols_i[" << count << "] = {\n    ";
    for (size_t i = 0; i < count; ++i) {
        ofs << std::setw(6) << m_symbols_i[i]
            << ((i + 1 == count) ? "" : (((i + 1) % 12 == 0) ? ",\n    " : ", "));
    }
    ofs << "\n};\n\n";

    ofs << "const int16_t rx_symbols_q[" << count << "] = {\n    ";
    for (size_t i = 0; i < count; ++i) {
        ofs << std::setw(6) << m_symbols_q[i]
            << ((i + 1 == count) ? "" : (((i + 1) % 12 == 0) ? ",\n    " : ", "));
    }
    ofs << "\n};\n\n#endif // TEST_RX_H\n";

    std::cout << "RX: Успешно экспортировано " << count
              << " символов в заголовочный файл " << filepath << "\n";
}

void Receiver::save_burst(const std::string& header_path, const std::string& pcm_path) const {
    if (m_symbols_i.empty()) return;

    save_header(header_path);

    std::ofstream f_sym(pcm_path, std::ios::binary);
    if (!f_sym.is_open()) {
        std::cerr << "Receiver::save_burst: ошибка открытия " << pcm_path << "\n";
        return;
    }
    for (size_t k = 0; k < m_symbols_i.size(); ++k) {
        const int16_t iq[2] = { m_symbols_i[k], m_symbols_q[k] };
        f_sym.write(reinterpret_cast<const char*>(iq), sizeof(iq));
    }
}
