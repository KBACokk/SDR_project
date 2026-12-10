#include "config.hpp"
#include <iostream>
#include <string_view>

bool AppConfig::parse(int argc, char** argv) {
    if (argc < 2 || argc > 4) {
        std::cout << "Использование: " << argv[0] << " <режим: 0-TX, 1-RX> [опционально: uri] [bpsk|qpsk]\n";
        std::cout << "Пример: " << argv[0] << " 0              (использует usb:1.11.5 по умолчанию)\n";
        std::cout << "Пример: " << argv[0] << " 1              (использует usb:1.13.5 по умолчанию)\n";
        std::cout << "Пример: " << argv[0] << " 0 usb:1.4.5    (явно заданный URI)\n";
        return false;
    }

    const std::string_view selected_mode(argv[1]);
    if (selected_mode == "0") {
        mode    = 0;
        rx_freq = 750e6;
        tx_freq = 800e6;
        rate    = 1e6;
        tx_gain = -40.0;
        rx_gain = 30.0;
        uri     = "usb:1.11.5";
    } else if (selected_mode == "1") {
        mode    = 1;
        rx_freq = 800e6;
        tx_freq = 750e6;
        rate    = 1e6;
        tx_gain = -40.0;
        rx_gain = 30.0;
        uri     = "usb:1.13.5";
    } else {
        std::cerr << "Неизвестный режим '" << selected_mode << "'. Укажите 0 (TX) или 1 (RX).\n";
        return false;
    }

    // Если передан опциональный аргумент с URI устройства
    if (argc >= 3) {
        const std::string_view arg_uri(argv[2]);
        if (arg_uri.empty()) {
            std::cerr << "URI устройства не может быть пустым.\n";
            return false;
        }
        if (arg_uri == "bpsk" || arg_uri == "BPSK") {
            modulation = ModType::BPSK;
        } else if (arg_uri == "qpsk" || arg_uri == "QPSK") {
            modulation = ModType::QPSK;
        } else {
            uri = std::string(arg_uri);
        }
    }

    if (argc == 4) {
        const std::string_view arg_mod(argv[3]);
        if (arg_mod == "bpsk" || arg_mod == "BPSK") {
            modulation = ModType::BPSK;
        } else if (arg_mod == "qpsk" || arg_mod == "QPSK") {
            modulation = ModType::QPSK;
        } else {
            std::cerr << "Неизвестная модуляция '" << arg_mod << "'. Используйте bpsk или qpsk.\n";
            return false;
        }
    }

    return true;
}
