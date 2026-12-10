#pragma once

#include <string>
#include <cstddef>
#include <cstdint>

inline const std::string DEFAULT_TX_BITSTRING =
    "01001000 01101111 01101110 01101111 01110010 00100000 "
    "01100110 01110010 01101111 01101101 00100000 "
    "01000010 01110010 01100001 01110100 01110011 01101011";

constexpr size_t SPS = 10;
constexpr size_t PERIOD = 1920; 
constexpr size_t TIMESTAMP_SAMPLES = 10; 
constexpr size_t PAYLOAD_SAMPLES = PERIOD - TIMESTAMP_SAMPLES;

constexpr size_t BURST_LENGTH_BUFFERS = 10;
constexpr size_t GAP_LENGTH_BUFFERS = 10;
constexpr size_t TOTAL_CYCLE_BUFFERS = BURST_LENGTH_BUFFERS + GAP_LENGTH_BUFFERS;

constexpr float DAC_SCALE_12BIT = 2047.0f;
constexpr float DIGITAL_GAIN = 0.85f;
constexpr float AMPLITUDE = DAC_SCALE_12BIT * DIGITAL_GAIN;

constexpr size_t RRC_SPAN = 6;
constexpr float  RRC_BETA = 0.35f;
constexpr size_t RRC_TAPS = 2 * RRC_SPAN * SPS + 1; 

constexpr size_t RX_SYMBOL_BUF_SIZE = 4096;
constexpr double RX_DETECT_RATIO = 4.0;
constexpr double RX_MIN_LEVEL = 30.0;

enum class ModType {
    BPSK,
    QPSK
};

enum class RxEvent {
    NONE = 0,
    BURST_START,
    BURST_ACTIVE,
    BURST_END
};
