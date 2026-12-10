#pragma once

#include <string>
#include "signal_common.hpp"

class AppConfig {
public:
    int         mode = 0;          // 0 - Tx, 1 - Rx
    ModType     modulation = ModType::QPSK;
    std::string uri = "usb:1.11.5";
    double      tx_freq = 800e6;
    double      rx_freq = 750e6;
    double      rate = 1e6;
    double      tx_gain = -40.0;
    double      rx_gain = 30.0;

    bool parse(int argc, char** argv);
};
