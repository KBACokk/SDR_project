#include "transmitter.hpp"
#include <iostream>
#include <algorithm>

Transmitter::Transmitter() {
    set_bitstring(DEFAULT_TX_BITSTRING);
}

void Transmitter::set_bitstring(const std::string& bitstr) {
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
        m_bit_idx = 0; 
    }
    return bit;
}

void Transmitter::generate_samples(std::vector<int16_t>& tx_buffer, size_t buffers_read, ModType mod) {
    size_t cycle_pos = buffers_read % TOTAL_CYCLE_BUFFERS;
    bool is_burst = (cycle_pos < BURST_LENGTH_BUFFERS);

    if (cycle_pos == 0) {
        m_bit_idx = 0;
        m_sample_in_symbol = 0;
    }

    size_t tx_mtu = tx_buffer.size() / 2;

    for (size_t n = 0; n < tx_mtu; ++n) {
        if (n < TIMESTAMP_SAMPLES) {
            continue;
        }

        float cur_i = 0.0f;
        float cur_q = 0.0f;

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

        float y_i = 0.0f, y_q = 0.0f;
        m_filter.push(cur_i, cur_q, y_i, y_q);

        float scaled_i = y_i * DIGITAL_GAIN * DAC_SCALE_12BIT;
        float scaled_q = y_q * DIGITAL_GAIN * DAC_SCALE_12BIT;

        scaled_i = std::clamp(scaled_i, -2047.0f, 2047.0f);
        scaled_q = std::clamp(scaled_q, -2047.0f, 2047.0f);

        int16_t dac_i = static_cast<int16_t>(scaled_i);
        int16_t dac_q = static_cast<int16_t>(scaled_q);

        tx_buffer[2 * n]     = static_cast<int16_t>(dac_i * 16);
        tx_buffer[2 * n + 1] = static_cast<int16_t>(dac_q * 16);

        m_sample_in_symbol = (m_sample_in_symbol + 1) % SPS;
    }
}

void Transmitter::pack_timestamp(std::vector<int16_t>& tx_buffer, long long tx_time) {
    if (tx_buffer.size() < 2 * TIMESTAMP_SAMPLES) return;

    tx_buffer[0] = static_cast<int16_t>(0x7FFF);
    tx_buffer[1] = static_cast<int16_t>(0x7FFF);

    for (size_t i = 0; i < 8; i++) {
        uint8_t byte = static_cast<uint8_t>((tx_time >> (i * 8)) & 0xFF);
        tx_buffer[2 * (1 + i)]     = static_cast<int16_t>(byte << 4);
        tx_buffer[2 * (1 + i) + 1] = static_cast<int16_t>(byte << 4);
    }

    tx_buffer[2 * 9]     = static_cast<int16_t>(0x7FFF);
    tx_buffer[2 * 9 + 1] = static_cast<int16_t>(0x7FFF);
}
