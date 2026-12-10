#pragma once

#include <vector>
#include <cstddef>
#include "signal_common.hpp"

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
