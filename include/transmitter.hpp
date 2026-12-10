#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>
#include "signal_common.hpp"
#include "rrc_filter.hpp"

class Transmitter {
public:
    Transmitter();
    void set_bitstring(const std::string& bitstr);
    size_t get_bit_count() const { return m_bits.size(); }
    void generate_samples(std::vector<int16_t>& tx_buffer, size_t buffers_read, ModType mod);
    void pack_timestamp(std::vector<int16_t>& tx_buffer, long long tx_time);

private:
    uint8_t get_next_bit();

    std::vector<uint8_t> m_bits;
    size_t               m_bit_idx = 0;
    size_t               m_sample_in_symbol = 0;
    RrcFilter            m_filter;
};
