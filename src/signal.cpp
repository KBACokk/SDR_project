#include "signal.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <algorithm>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ===========================================================================
// RrcFilter
// ===========================================================================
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

    // Нормировка по энергии sum(h^2) = 1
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

// ===========================================================================
// Transmitter
// ===========================================================================
Transmitter::Transmitter() {
    set_bitstring(DEFAULT_TX_BITSTRING);
}

void Transmitter::set_bitstring(const std::string& bitstr) {
    // Синхропреамбула Баркера (11 бит: 1 1 1 0 0 0 1 0 0 1 0)
    static const uint8_t barker11[11] = {1, 1, 1, 0, 0, 0, 1, 0, 0, 1, 0};

    m_bits.clear();
    m_bits.reserve(bitstr.size() + 11);

    for (uint8_t bit : barker11) {
        m_bits.push_back(bit);
    }

    for (char c : bitstr) {
        if (c == '0') {
            m_bits.push_back(0);
        } else if (c == '1') {
            m_bits.push_back(1);
        }
    }

    m_bit_idx = 0;
    std::cout << "TX: Загружен битовый вектор. Всего бит (с преамбулой Баркера): "
              << m_bits.size() << "\n";
}

uint8_t Transmitter::get_next_bit() {
    if (m_bits.empty()) {
        set_bitstring(DEFAULT_TX_BITSTRING);
    }
    uint8_t bit = m_bits[m_bit_idx++];
    if (m_bit_idx >= m_bits.size()) {
        m_bit_idx = 0; // циклический повтор сообщения внутри пачки
    }
    return bit;
}

void Transmitter::generate_samples(std::vector<int16_t>& tx_buffer, size_t buffers_read, ModType mod) {
    size_t cycle_pos = buffers_read % TOTAL_CYCLE_BUFFERS;
    bool is_burst = (cycle_pos < BURST_LENGTH_BUFFERS);

    // В начале каждой новой пачки сбрасываем позицию в начало сообщения (Баркер + биты)
    if (cycle_pos == 0) {
        m_bit_idx = 0;
        m_sample_in_symbol = 0;
    }

    size_t tx_mtu = tx_buffer.size() / 2;

    // Первые TIMESTAMP_SAMPLES (10 отсчетов) зарезервированы под pack_timestamp (1920 - 10)
    for (size_t n = 0; n < tx_mtu; ++n) {
        if (n < TIMESTAMP_SAMPLES) {
            continue;
        }

        float cur_i = 0.0f;
        float cur_q = 0.0f;

        // В начале каждого символа (upsampling: 1 ненулевой отсчёт, 9 нулей)
        if (is_burst && m_sample_in_symbol == 0) {
            if (mod == ModType::BPSK) {
                uint8_t bit = get_next_bit();
                cur_i = bit ? -1.0f : 1.0f;
                cur_q = 0.0f;
            } else if (mod == ModType::QPSK) {
                uint8_t b0 = get_next_bit();
                uint8_t b1 = get_next_bit();
                cur_i = b0 ? -0.7071f : 0.7071f;
                cur_q = b1 ? -0.7071f : 0.7071f;
            }
        }

        // Свёртка с формирующим RRC-фильтром
        float y_i = 0.0f, y_q = 0.0f;
        m_filter.push(cur_i, cur_q, y_i, y_q);

        // === Домножение на константу 12 БИТ ===
        float scaled_i = y_i * DIGITAL_GAIN * DAC_SCALE_12BIT;
        float scaled_q = y_q * DIGITAL_GAIN * DAC_SCALE_12BIT;

        // Ограничение диапазона ЦАП 12 бит [-2047, 2047]
        scaled_i = std::clamp(scaled_i, -2047.0f, 2047.0f);
        scaled_q = std::clamp(scaled_q, -2047.0f, 2047.0f);

        int16_t dac_i = static_cast<int16_t>(scaled_i);
        int16_t dac_q = static_cast<int16_t>(scaled_q);

        // Сдвиг влево на 4 бита (выравнивание в CS16 для AD9363)
        tx_buffer[2 * n]     = static_cast<int16_t>(dac_i << 4);
        tx_buffer[2 * n + 1] = static_cast<int16_t>(dac_q << 4);

        m_sample_in_symbol = (m_sample_in_symbol + 1) % SPS;
    }
}

void Transmitter::pack_timestamp(std::vector<int16_t>& tx_buffer, long long tx_time) {
    if (tx_buffer.size() < 2 * TIMESTAMP_SAMPLES) return;

    // Отсчёт 0: Синхропреамбула заголовка
    tx_buffer[0] = static_cast<int16_t>(0x7FFF);
    tx_buffer[1] = static_cast<int16_t>(0x7FFF);

    // Отсчёты 1..8: 8 байт времени tx_time
    for (size_t i = 0; i < 8; i++) {
        uint8_t byte = static_cast<uint8_t>((tx_time >> (i * 8)) & 0xFF);
        tx_buffer[2 * (1 + i)]     = static_cast<int16_t>(byte << 4);
        tx_buffer[2 * (1 + i) + 1] = static_cast<int16_t>(byte << 4);
    }

    // Отсчёт 9: Замыкающий маркер заголовка
    tx_buffer[2 * 9]     = static_cast<int16_t>(0x7FFF);
    tx_buffer[2 * 9 + 1] = static_cast<int16_t>(0x7FFF);
}

// ===========================================================================
// Receiver
// ===========================================================================
Receiver::Receiver() {
    m_energy.resize(SPS, 0.0);
    m_energy2.resize(SPS, 0.0);
    m_cnt.resize(SPS, 0);
    m_symbols_i.reserve(RX_SYMBOL_BUF_SIZE);
    m_symbols_q.reserve(RX_SYMBOL_BUF_SIZE);
}

void Receiver::reset() {
    m_filter.reset();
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
    if (v > 32767.0f)  return 32767;
    if (v < -32768.0f) return -32768;
    return static_cast<int16_t>(v + (v >= 0.0f ? 0.5f : -0.5f));
}

RxEvent Receiver::process(const std::vector<int16_t>& rx_buffer, double& level_out) {
    size_t rx_mtu = rx_buffer.size() / 2;
    if (rx_mtu == 0) return RxEvent::NONE;

    std::vector<float> filt_i(rx_mtu, 0.0f);
    std::vector<float> filt_q(rx_mtu, 0.0f);

    size_t nsym = 0;
    double mag_sum = 0.0;
    std::vector<int16_t> buf_sym_i, buf_sym_q;

    // 1. Согласованный фильтр (свёртка) + накопление энергии по 10 фазам
    size_t ph = m_phase;
    for (size_t n = 0; n < rx_mtu; ++n) {
        float y_i = 0.0f, y_q = 0.0f;
        m_filter.push(static_cast<float>(rx_buffer[2 * n]),
                      static_cast<float>(rx_buffer[2 * n + 1]),
                      y_i, y_q);

        filt_i[n] = y_i;
        filt_q[n] = y_q;

        double mag2 = static_cast<double>(y_i) * y_i + static_cast<double>(y_q) * y_q;
        m_energy[ph]  += mag2;
        m_energy2[ph] += mag2 * mag2;
        m_cnt[ph]++;

        ph = (ph + 1 == SPS) ? 0 : ph + 1;
    }

    // Защита от неограниченного накопления при длительной непрерывной работе
    if (m_cnt[0] > 10000) {
        for (size_t p = 0; p < SPS; ++p) {
            m_energy[p] *= 0.5;
            m_energy2[p] *= 0.5;
            m_cnt[p] /= 2;
        }
    }

    // 2. Оценка оптимальной символьной фазы: минимум дисперсии энергии
    size_t best = 0;
    double best_val = -1.0;
    for (size_t p = 0; p < SPS; ++p) {
        if (!m_cnt[p]) continue;
        double mean  = m_energy[p] / static_cast<double>(m_cnt[p]);
        double mean2 = m_energy2[p] / static_cast<double>(m_cnt[p]);
        double var   = mean2 - mean * mean;
        if (best_val < 0.0 || var < best_val) {
            best_val = var;
            best = p;
        }
    }

    ph = m_phase;
    for (size_t n = 0; n < rx_mtu; ++n) {
        if (ph == best) {
            buf_sym_i.push_back(clamp_i16(filt_i[n]));
            buf_sym_q.push_back(clamp_i16(filt_q[n]));
            mag_sum += std::sqrt(static_cast<double>(filt_i[n]) * filt_i[n] +
                                 static_cast<double>(filt_q[n]) * filt_q[n]);
            nsym++;
        }
        ph = (ph + 1 == SPS) ? 0 : ph + 1;
    }
    m_phase = ph;

    double level = (nsym > 0) ? (mag_sum / static_cast<double>(nsym)) : 0.0;
    level_out = level;

    double threshold = m_noise * RX_DETECT_RATIO;
    if (threshold < RX_MIN_LEVEL) threshold = RX_MIN_LEVEL;

    bool active = (level > threshold);
    RxEvent ev = RxEvent::NONE;

    if (active && !m_burst_active) {
        m_burst_active = true;
        m_symbols_i.clear();
        m_symbols_q.clear();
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
        for (size_t k = 0; k < buf_sym_i.size() && m_symbols_i.size() < RX_SYMBOL_BUF_SIZE; ++k) {
            m_symbols_i.push_back(buf_sym_i[k]);
            m_symbols_q.push_back(buf_sym_q[k]);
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

    size_t count = m_symbols_i.size();
    ofs << "// Символьные отсчёты после согласованного фильтра (сгенерировано автоматически)\n";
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
