#pragma once

#include <vector>
#include <complex>
#include <cstddef>
#include "signal_common.hpp"

class CostasLoop {
public:
    CostasLoop(double loop_bw = 0.02, ModType mod = ModType::QPSK);
    void reset();

    void push(float in_i, float in_q, float& out_i, float& out_q);

    void process(const std::vector<float>& in_i,
                 const std::vector<float>& in_q,
                 std::vector<float>& out_i,
                 std::vector<float>& out_q);

    void set_modulation(ModType mod) { m_mod = mod; }
    double get_phase() const { return m_phase; }
    double get_frequency() const { return m_freq; }

private:
    ModType m_mod = ModType::QPSK;
    double  m_phase = 0.0;
    double  m_freq = 0.0;
    double  m_alpha = 0.08;
    double  m_beta = 0.002; 
};

int find_barker11_sync(const std::vector<float>& sym_i, 
                       const std::vector<float>& sym_q, 
                       float threshold = 8.0f);
