#include "config.hpp"
#include <iostream>
#include <cstdlib>

bool AppConfig::parse(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "Использование: " << argv[0] << " <режим: 0-TX, 1-RX> [опционально: uri]\n";
        std::cout << "Пример: " << argv[0] << " 0              (использует usb:1.11.5 по умолчанию)\n";
        std::cout << "Пример: " << argv[0] << " 1              (использует usb:1.13.5 по умолчанию)\n";
        std::cout << "Пример: " << argv[0] << " 0 usb:1.4.5    (явно заданный URI)\n";
        return false;
    }

    mode = std::atoi(argv[1]);
    if (mode == 0) {
        rx_freq = 750e6;
        tx_freq = 800e6;
        rate    = 1e6;
        tx_gain = -40.0;
        rx_gain = 30.0;
        uri     = "usb:1.11.5";
    } else {
        rx_freq = 800e6;
        tx_freq = 750e6;
        rate    = 1e6;
        tx_gain = -40.0;
        rx_gain = 30.0;
        uri     = "usb:1.13.5";
    }

    // Если передан опциональный аргумент с URI устройства
    if (argc >= 3) {
        uri = argv[2];
    }
    
    return true;
}
