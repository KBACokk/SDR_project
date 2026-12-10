#pragma once

#include <vector>
#include <complex>
#include <cstddef>
#include <cstdint>

enum class SymbolSyncMethod {
    DISPERSION_SCAN,
    GARDNER_TED,
    MUELLER_MULLER
};

// Однопроходное извлечение индексов методом Гарднера (для одиночного буфера)
std::vector<size_t> gardner_ted_indices(const std::vector<float>& in_i,
                                        const std::vector<float>& in_q,
                                        size_t sps = 10,
                                        double BnTs = 0.05,
                                        double Kp = 0.02);

// Однопроходная тактовая синхронизация Мюллера-Мюллера (для одиночного буфера)
void clock_recovery_mueller_muller(const std::vector<float>& in_i,
                                   const std::vector<float>& in_q,
                                   std::vector<float>& out_i,
                                   std::vector<float>& out_q,
                                   double sps = 10.0,
                                   double gain = 0.01);

// Потоковый символьный синхронизатор Гарднера с сохранением фазы между буферами
class GardnerTimingRecovery {
public:
    GardnerTimingRecovery(size_t sps = 10, double BnTs = 0.05, double Kp = 0.02);
    void reset();
    void process(const std::vector<float>& in_i,
                 const std::vector<float>& in_q,
                 double level,
                 std::vector<float>& sym_i,
                 std::vector<float>& sym_q);

private:
    size_t m_sps = 10;
    double m_K1 = 0.0;
    double m_K2 = 0.0;
    double m_p1 = 0.0;
    double m_p2 = 0.0;
    int    m_tau = 0;
    int    m_next_pos = 10;
    float  m_prev_i = 0.0f;
    float  m_prev_q = 0.0f;
    bool   m_has_prev = false;
};

// Потоковый символьный синхронизатор Мюллера-Мюллера с сохранением дробной фазы
class MuellerMullerRecovery {
public:
    explicit MuellerMullerRecovery(size_t sps = 10, double gain = 0.01);
    void reset();
    void process(const std::vector<float>& in_i,
                 const std::vector<float>& in_q,
                 double level,
                 std::vector<float>& sym_i,
                 std::vector<float>& sym_q);

private:
    size_t              m_sps = 10;
    double              m_gain = 0.01;
    double              m_next_sample = 0.0;
    std::complex<float> m_previous{};
    std::complex<float> m_older{};
    unsigned            m_history = 0;
};
