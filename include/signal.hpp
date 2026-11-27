#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>

// Битовая последовательность по умолчанию ("Honor from Bratsk" в битах).
// Можно вставлять любую готовую строку из '0' и '1' с пробелами или без.
const std::string DEFAULT_TX_BITSTRING =
    "01001000 01101111 01101110 01101111 01110010 00100000 "
    "01100110 01110010 01101111 01101101 00100000 "
    "01000010 01110010 01100001 01110100 01110011 01101011";

constexpr size_t SPS = 10;               // N=10 upsampler (1 отсчет символа, 9 нулей)
constexpr size_t PERIOD = 1920;          // Размер буфера кадра PlutoSDR
constexpr size_t TIMESTAMP_SAMPLES = 10; // 10 отсчетов зарезервировано под timestamp (1920 - 10)
constexpr size_t PAYLOAD_SAMPLES = PERIOD - TIMESTAMP_SAMPLES;

constexpr size_t BURST_LENGTH_BUFFERS = 10;
constexpr size_t GAP_LENGTH_BUFFERS = 10;
constexpr size_t TOTAL_CYCLE_BUFFERS = BURST_LENGTH_BUFFERS + GAP_LENGTH_BUFFERS;

// Масштабирование под 12-битный ЦАП AD9363 (±2047) и домножение силы сигнала на константу
constexpr float DAC_SCALE_12BIT = 2047.0f;
constexpr float DIGITAL_GAIN = 0.85f; // Домножение силы сигнала на константу
constexpr float AMPLITUDE = DAC_SCALE_12BIT * DIGITAL_GAIN;

// Параметры формирующего (TX) / согласованного (RX) фильтра RRC
constexpr size_t RRC_SPAN = 6;
constexpr float  RRC_BETA = 0.35f;
constexpr size_t RRC_TAPS = 2 * RRC_SPAN * SPS + 1; // 121 отвод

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

// Класс КИХ-фильтра (FIR / RRC)
class RrcFilter {
public:
    RrcFilter();
    void reset();
    void push(float in_i, float in_q, float& out_i, float& out_q);

private:
    void init_taps();

    std::vector<float> m_taps;
    std::vector<float> m_hist_i;
    std::vector<float> m_hist_q;
    size_t             m_pos = 0;
};

// Класс Передатчика (Transmitter)
class Transmitter {
public:
    Transmitter();

    // Загрузка готовой битовой строки (пробелы игнорируются)
    void set_bitstring(const std::string& bitstr);
    size_t get_bit_count() const { return m_bits.size(); }

    // Генерация отсчетов в буфер: биты -> QPSK -> upsampling N=10 -> RRC -> * const (±2047) << 4
    void generate_samples(std::vector<int16_t>& tx_buffer, size_t buffers_read, ModType mod);

    // Упаковка временной метки строго в первые 10 сэмплов кадра (1920 - 10)
    void pack_timestamp(std::vector<int16_t>& tx_buffer, long long tx_time);

private:
    uint8_t get_next_bit();

    std::vector<uint8_t> m_bits;
    size_t               m_bit_idx = 0;
    size_t               m_sample_in_symbol = 0;
    RrcFilter            m_filter;
};

// ===========================================================================
// Класс Приёмника (Receiver)
// ===========================================================================
class Receiver {
public:
    Receiver();
    void reset();

    // Обработка входного буфера АЦП: RRC-фильтрация, стробирование (децимация / 10), детект пачки
    RxEvent process(const std::vector<int16_t>& rx_buffer, double& level_out);

    // Доступ к извлечённым символам после согласованного фильтра
    const std::vector<int16_t>& get_symbols_i() const { return m_symbols_i; }
    const std::vector<int16_t>& get_symbols_q() const { return m_symbols_q; }
    size_t get_symbol_count() const { return m_symbols_i.size(); }

    // Экспорт символов в заголовочный файл test_rx.h (const x[] = { ... })
    void save_header(const std::string& filepath) const;

private:
    RrcFilter           m_filter;
    double              m_noise = 20.0;
    bool                m_burst_active = false;
    size_t              m_phase = 0;
    std::vector<double> m_energy;
    std::vector<double> m_energy2;
    std::vector<size_t> m_cnt;

    std::vector<int16_t> m_symbols_i;
    std::vector<int16_t> m_symbols_q;
};
