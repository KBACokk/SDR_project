#pragma once

#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>
#include "signal_common.hpp"
#include "rrc_filter.hpp"
#include "time_sync.hpp"
#include "freq_sync.hpp"

class Receiver {
public:
    explicit Receiver(ModType modulation = ModType::QPSK);
    void reset();

    RxEvent process(const std::vector<int16_t>& rx_buffer, double& level_out);

    const std::vector<int16_t>& get_symbols_i() const { return m_symbols_i; }
    const std::vector<int16_t>& get_symbols_q() const { return m_symbols_q; }
    size_t get_symbol_count() const { return m_symbols_i.size(); }

    void save_header(const std::string& filepath) const;
    void save_burst(const std::string& header_path = "test_rx.h",
                    const std::string& pcm_path = "rx_symbols.pcm") const;

    void set_modulation(ModType mod) { m_costas.set_modulation(mod); }
    void set_sync_method(SymbolSyncMethod method) { m_sync_method = method; }
    SymbolSyncMethod get_sync_method() const { return m_sync_method; }

    void set_costas_enabled(bool enabled) { m_costas_enabled = enabled; }
    bool is_costas_enabled() const { return m_costas_enabled; }

    CostasLoop& get_costas_loop() { return m_costas; }
    GardnerTimingRecovery& get_gardner() { return m_gardner; }
    MuellerMullerRecovery& get_mueller() { return m_mueller; }

private:
    RrcFilter             m_filter;
    SymbolSyncMethod      m_sync_method = SymbolSyncMethod::GARDNER_TED;
    GardnerTimingRecovery m_gardner;
    MuellerMullerRecovery m_mueller;
    CostasLoop            m_costas;
    bool                  m_costas_enabled = true;

    double                m_noise = 20.0;
    bool                  m_burst_active = false;
    size_t                m_phase = 0;
    std::vector<double>   m_energy;
    std::vector<double>   m_energy2;
    std::vector<size_t>   m_cnt;

    std::vector<int16_t>  m_symbols_i;
    std::vector<int16_t>  m_symbols_q;
};
