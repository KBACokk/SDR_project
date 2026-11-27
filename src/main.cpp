#include <SoapySDR/Device.h>
#include <SoapySDR/Formats.h>
#include <iostream>
#include <vector>
#include <cmath>
#include <fstream>
#include <csignal>
#include <atomic>

#include "config.hpp"
#include "signal.hpp"
#include "gui.hpp"

// Флаг для корректной остановки циклов по Ctrl+C (SIGINT / SIGTERM)
static std::atomic<bool> g_running{true};

static void signal_handler(int) {
    g_running = false;
}

int main(int argc, char** argv) {
    // Регистрация обработчиков сигналов прерывания
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    AppConfig config;
    if (!config.parse(argc, argv)) {
        return EXIT_FAILURE;
    }

    std::cout << "========================================================\n";
    std::cout << "  Запуск SDR модуля: " << (config.mode == 0 ? "ПЕРЕДАТЧИК (TX)" : "ПРИЁМНИК (RX)") << "\n";
    std::cout << "  Устройство URI : " << config.uri << "\n";
    std::cout << "  Частота TX     : " << config.tx_freq / 1e6 << " МГц, Gain: " << config.tx_gain << " дБ\n";
    std::cout << "  Частота RX     : " << config.rx_freq / 1e6 << " МГц, Gain: " << config.rx_gain << " дБ\n";
    std::cout << "  Sample Rate    : " << config.rate / 1e6 << " Мвыб/с\n";
    std::cout << "========================================================\n";

    SoapySDRKwargs args = {};
    SoapySDRKwargs_set(&args, "driver", "plutosdr");
    SoapySDRKwargs_set(&args, "uri", config.uri.c_str());
    SoapySDRKwargs_set(&args, "direct", "1");
    SoapySDRKwargs_set(&args, "timestamp_every", "1920");
    SoapySDRKwargs_set(&args, "loopback", "0");

    SoapySDRDevice* sdr = SoapySDRDevice_make(&args);
    SoapySDRKwargs_clear(&args);

    if (sdr == nullptr) {
        std::cerr << "Ошибка инициализации SDR устройства (" << config.uri << "): " 
                  << SoapySDRDevice_lastError() << "\n";
        return EXIT_FAILURE;
    }

    // Настройка RX тракта
    if (SoapySDRDevice_setSampleRate(sdr, SOAPY_SDR_RX, 0, config.rate) != 0)
        std::cerr << "Предупреждение: setSampleRate RX fail: " << SoapySDRDevice_lastError() << "\n";
    if (SoapySDRDevice_setFrequency(sdr, SOAPY_SDR_RX, 0, config.rx_freq, nullptr) != 0)
        std::cerr << "Предупреждение: setFrequency RX fail: " << SoapySDRDevice_lastError() << "\n";
    if (SoapySDRDevice_setGain(sdr, SOAPY_SDR_RX, 0, config.rx_gain) != 0)
        std::cerr << "Предупреждение: setGain RX fail: " << SoapySDRDevice_lastError() << "\n";

    // Настройка TX тракта
    if (SoapySDRDevice_setSampleRate(sdr, SOAPY_SDR_TX, 0, config.rate) != 0)
        std::cerr << "Предупреждение: setSampleRate TX fail: " << SoapySDRDevice_lastError() << "\n";
    if (SoapySDRDevice_setFrequency(sdr, SOAPY_SDR_TX, 0, config.tx_freq, nullptr) != 0)
        std::cerr << "Предупреждение: setFrequency TX fail: " << SoapySDRDevice_lastError() << "\n";
    if (SoapySDRDevice_setGain(sdr, SOAPY_SDR_TX, 0, config.tx_gain) != 0)
        std::cerr << "Предупреждение: setGain TX fail: " << SoapySDRDevice_lastError() << "\n";

    size_t channels[] = {0};
    size_t channel_count = 1;

    // В RX режиме создаем только RX поток; в TX режиме открываем TX (и RX для синхронизации FPGA-таймштампов)
    SoapySDRStream* rxStream = SoapySDRDevice_setupStream(
        sdr, SOAPY_SDR_RX, SOAPY_SDR_CS16, channels, channel_count, nullptr);
    if (!rxStream) {
        std::cerr << "setupStream RX fail: " << SoapySDRDevice_lastError() << "\n";
        SoapySDRDevice_unmake(sdr);
        return EXIT_FAILURE;
    }

    SoapySDRStream* txStream = nullptr;
    if (config.mode == 0) {
        txStream = SoapySDRDevice_setupStream(
            sdr, SOAPY_SDR_TX, SOAPY_SDR_CS16, channels, channel_count, nullptr);
        if (!txStream) {
            std::cerr << "setupStream TX fail: " << SoapySDRDevice_lastError() << "\n";
            SoapySDRDevice_closeStream(sdr, rxStream);
            SoapySDRDevice_unmake(sdr);
            return EXIT_FAILURE;
        }
    }

    size_t rx_mtu = SoapySDRDevice_getStreamMTU(sdr, rxStream);
    size_t tx_mtu = (txStream != nullptr) ? SoapySDRDevice_getStreamMTU(sdr, txStream) : rx_mtu;
    std::cout << "Stream MTU - RX: " << rx_mtu;
    if (txStream != nullptr) std::cout << ", TX: " << tx_mtu;
    std::cout << "\n";

    std::vector<int16_t> tx_buffer(2 * tx_mtu, 0);
    std::vector<int16_t> rx_buffer(2 * rx_mtu, 0);

    if (SoapySDRDevice_activateStream(sdr, rxStream, 0, 0, 0) != 0)
        std::cerr << "activateStream RX fail: " << SoapySDRDevice_lastError() << "\n";
    if (txStream != nullptr) {
        if (SoapySDRDevice_activateStream(sdr, txStream, 0, 0, 0) != 0)
            std::cerr << "activateStream TX fail: " << SoapySDRDevice_lastError() << "\n";
    }

    // Создание объектов ЦОС Передатчика и Приёмника
    Transmitter transmitter;
    Receiver    receiver;

    // Инициализация ImGUI: запускается ТОЛЬКО при режиме приёмника (config.mode == 1)
    ImGuiViewer gui;
    bool gui_enabled = false;
    if (config.mode == 1) {
        gui_enabled = gui.init("Adalm Pluto SDR - ImGui Dashboard (RX)");
        if (!gui_enabled) {
            std::cerr << "Предупреждение: ImGUI не удалось инициализировать, приёмник работает в консольном режиме.\n";
        }
    } else {
        std::cout << "[TX Режим] Графический интерфейс отключён. Передатчик работает в фоновом/консольном режиме.\n";
    }

    GuiData gui_data;
    gui_data.tx_bitstring = DEFAULT_TX_BITSTRING;

    const long timeoutUs = 400000;
    const std::string dump_name = (config.mode == 0) ? "Txdata.pcm" : "Rxdata.pcm";
    std::ofstream dump_file(dump_name, std::ios::binary);

    size_t rx_samples = 0;

    // Очистка приёмного тракта (дрейн начального буфера с защитой от зависания)
    size_t drained = 0;
    for (size_t attempt = 0; attempt < 40 && drained < 16; ++attempt) {
        void* rx_buffs[] = { rx_buffer.data() };
        int flags = 0;
        long long t = 0;
        int sr = SoapySDRDevice_readStream(sdr, rxStream, rx_buffs, rx_mtu, &flags, &t, timeoutUs);
        if (sr >= 0) drained++;
    }

    std::cout << "Запуск основного цикла работы "
              << (config.mode == 0 ? "(бесконечная передача, Ctrl+C для выхода)" : "(приём данных)")
              << "...\n";

    size_t buffers_read = 0;

    // Бесконечный цикл передачи/приёма до прерывания по Ctrl+C или закрытия окна ImGui
    while (g_running) {
        if (gui_enabled && gui.should_close()) {
            std::cout << "\nОкно ImGUI закрыто пользователем. Завершение работы...\n";
            break;
        }

        void* rx_buffs[] = { rx_buffer.data() };
        int flags = 0;
        long long timeNs = 0;

        int sr = SoapySDRDevice_readStream(sdr, rxStream, rx_buffs, rx_mtu, &flags, &timeNs, timeoutUs);
        if (sr < 0) {
            if (!g_running) break;
            continue;
        }

        if (config.mode == 1 && dump_file.is_open()) {
            dump_file.write(reinterpret_cast<const char*>(rx_buffer.data()), sr * 2 * sizeof(int16_t));
        }

        // ===================================================================
        // РЕЖИМ 1: ПРИЁМНИК
        // ===================================================================
        if (config.mode == 1) {
            double rx_level = 0.0;
            RxEvent rx_event = receiver.process(rx_buffer, rx_level);

            gui_data.level = rx_level;
            gui_data.burst_active = (rx_event == RxEvent::BURST_START || rx_event == RxEvent::BURST_ACTIVE);

            if (rx_event == RxEvent::BURST_START) {
                std::cout << "RX: начало пачки, RSSI: " << rx_level << ", отсчёт: " << rx_samples << "\n";
            } else if (rx_event == RxEvent::BURST_END) {
                std::cout << "RX: конец пачки, символов принято: " << receiver.get_symbol_count() << "\n";

                if (receiver.get_symbol_count() > 0) {
                    receiver.save_header("test_rx.h");

                    std::ofstream f_sym("rx_symbols.pcm", std::ios::binary);
                    if (f_sym.is_open()) {
                        for (size_t k = 0; k < receiver.get_symbol_count(); ++k) {
                            int16_t si = receiver.get_symbols_i()[k];
                            int16_t sq = receiver.get_symbols_q()[k];
                            f_sym.write(reinterpret_cast<const char*>(&si), sizeof(int16_t));
                            f_sym.write(reinterpret_cast<const char*>(&sq), sizeof(int16_t));
                        }
                    }
                }
            }

            // Передаём накопленные символы в диаграмму созвездия ImGui
            if (receiver.get_symbol_count() > 0) {
                gui_data.sym_i.assign(receiver.get_symbols_i().begin(), receiver.get_symbols_i().end());
                gui_data.sym_q.assign(receiver.get_symbols_q().begin(), receiver.get_symbols_q().end());
            }

            rx_samples += static_cast<size_t>(sr);

            // Отрисовка ImGUI для приёмника
            if (gui_enabled) {
                // Обновляем огибающую при приёме пачки либо если пока нет данных или сигнал выше шума
                if (gui_data.burst_active || gui_data.amp_history.empty() || rx_level > RX_MIN_LEVEL * 1.5) {
                    gui_data.amp_history.clear();
                    size_t n_disp = std::min(size_t(500), rx_buffer.size() / 2);
                    for (size_t i = 0; i < n_disp; ++i) {
                        float real = static_cast<float>(rx_buffer[2 * i]);
                        float imag = static_cast<float>(rx_buffer[2 * i + 1]);
                        gui_data.amp_history.push_back(std::sqrt(real * real + imag * imag));
                    }
                }
                gui.render(config, gui_data);
            }
        }

        // ===================================================================
        // РЕЖИМ 0: ПЕРЕДАТЧИК (БЕСКОНЕЧНАЯ ЦИКЛИЧЕСКАЯ ПЕРЕДАЧА БИТОВ)
        // ===================================================================
        if (config.mode == 0 && txStream != nullptr) {
            // Формирование сэмплов: биты -> модуляция QPSK -> upsampling N=10 -> RRC -> * константа (±2047) << 4
            transmitter.generate_samples(tx_buffer, buffers_read, ModType::QPSK);

            // Метка времени: синхронизация с FPGA аппаратным временем (+ 4 мс вперед)
            long long tx_time = timeNs + (4 * 1000 * 1000LL);
            transmitter.pack_timestamp(tx_buffer, tx_time);

            if (dump_file.is_open()) {
                dump_file.write(reinterpret_cast<const char*>(tx_buffer.data()), tx_mtu * 2 * sizeof(int16_t));
            }

            if (buffers_read > 0) {
                void* tx_buffs[] = { tx_buffer.data() };
                int tx_flags = SOAPY_SDR_HAS_TIME;

                int st = SoapySDRDevice_writeStream(sdr, txStream, (const void* const*)tx_buffs,
                                                    tx_mtu, &tx_flags, tx_time, timeoutUs);
                if (static_cast<size_t>(st) != tx_mtu) {
                    std::cerr << "\nTX Ошибка отправки: " << st << " (" << SoapySDRDevice_lastError() << ")\n";
                }
            }

            // Индикация прогресса передачи в консоли (без запуска тяжелого GUI)
            if (buffers_read % 100 == 0) {
                std::cout << "\r[TX] Непрерывная передача строки... Буферов отправлено: "
                          << buffers_read << " (пакетов: " << (buffers_read / TOTAL_CYCLE_BUFFERS)
                          << ") | [Ctrl+C для остановки]" << std::flush;
            }
        }

        ++buffers_read;
    }

    std::cout << "\n\nОстановка потоков и освобождение ресурсов...\n";

    if (dump_file.is_open()) dump_file.close();

    if (rxStream != nullptr) {
        SoapySDRDevice_deactivateStream(sdr, rxStream, 0, 0);
        SoapySDRDevice_closeStream(sdr, rxStream);
    }

    if (txStream != nullptr) {
        SoapySDRDevice_deactivateStream(sdr, txStream, 0, 0);
        SoapySDRDevice_closeStream(sdr, txStream);
    }

    SoapySDRDevice_unmake(sdr);

    if (gui_enabled) {
        gui.cleanup();
    }

    std::cout << "Программа успешно завершила работу. Передано/принято буферов: " << buffers_read << "\n";
    return EXIT_SUCCESS;
}
