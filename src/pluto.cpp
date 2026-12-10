#include "pluto.hpp"
#include "gui.hpp"
#include "receiver.hpp"
#include "transmitter.hpp"

#include <SoapySDR/Device.h>
#include <SoapySDR/Formats.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>

constexpr long TIMEOUT_US = 400000;

static SoapySDRStream* open_stream(SoapySDRDevice* device, int direction, const SoapySDRKwargs& args) {
    const size_t channel = 0;
    SoapySDRStream* stream = SoapySDRDevice_setupStream(
        device, direction, SOAPY_SDR_CS16, &channel, 1, &args);
    if (stream && SoapySDRDevice_activateStream(device, stream, 0, 0, 0) == 0) {
        return stream;
    }

    std::cerr << "Ошибка запуска потока: " << SoapySDRDevice_lastError() << "\n";
    if (stream) {
        SoapySDRDevice_closeStream(device, stream);
    }
    return nullptr;
}

static void close_stream(SoapySDRDevice* device, SoapySDRStream* stream) {
    SoapySDRDevice_deactivateStream(device, stream, 0, 0);
    SoapySDRDevice_closeStream(device, stream);
}

static bool configure_direction(SoapySDRDevice* device, const AppConfig& config, int direction) {
    const bool is_tx = (direction == SOAPY_SDR_TX);
    const char* label = is_tx ? "TX" : "RX";

    if (SoapySDRDevice_setSampleRate(device, direction, 0, config.rate) != 0) {
        std::cerr << "Предупреждение: setSampleRate " << label << " fail: " << SoapySDRDevice_lastError() << "\n";
        return false;
    }
    if (SoapySDRDevice_setFrequency(device, direction, 0, is_tx ? config.tx_freq : config.rx_freq, nullptr) != 0) {
        std::cerr << "Предупреждение: setFrequency " << label << " fail: " << SoapySDRDevice_lastError() << "\n";
        return false;
    }
    if (SoapySDRDevice_setGain(device, direction, 0, is_tx ? config.tx_gain : config.rx_gain) != 0) {
        std::cerr << "Предупреждение: setGain " << label << " fail: " << SoapySDRDevice_lastError() << "\n";
        return false;
    }
    return true;
}

static int read_iq(SoapySDRDevice* device, SoapySDRStream* stream,
                   std::vector<int16_t>& iq, int& flags, long long& time_ns) {
    void* buffs[] = { iq.data() };
    return SoapySDRDevice_readStream(device, stream, buffs, iq.size() / 2, &flags, &time_ns, TIMEOUT_US);
}

static void drain_rx_stream(SoapySDRDevice* device, SoapySDRStream* rx, std::vector<int16_t>& rx_buffer) {
    size_t drained = 0;
    for (size_t attempt = 0; attempt < 40 && drained < 16; ++attempt) {
        int flags = 0;
        long long t = 0;
        if (read_iq(device, rx, rx_buffer, flags, t) >= 0) {
            ++drained;
        }
    }
}

static bool run_tx(SoapySDRDevice* device, SoapySDRStream* rx, SoapySDRStream* tx,
                   const AppConfig& config, const volatile std::sig_atomic_t& running) {
    const size_t rx_mtu = SoapySDRDevice_getStreamMTU(device, rx);
    const size_t tx_mtu = SoapySDRDevice_getStreamMTU(device, tx);
    std::cout << "Stream MTU - RX: " << rx_mtu << ", TX: " << tx_mtu << "\n";

    if (rx_mtu == 0 || tx_mtu == 0) {
        std::cerr << "Некорректный размер буфера Pluto\n";
        return false;
    }

    std::vector<int16_t> rx_buffer(2 * rx_mtu, 0);
    std::vector<int16_t> tx_buffer(2 * tx_mtu, 0);

    drain_rx_stream(device, rx, rx_buffer);

    Transmitter transmitter;
    std::ofstream dump_file("Txdata.pcm", std::ios::binary);
    std::cout << "[TX Режим] Графический интерфейс отключён. Передатчик работает в консольном режиме.\n";
    std::cout << "Запуск основного цикла работы (бесконечная передача, Ctrl+C для выхода)...\n";

    size_t buffers_read = 0;
    while (running) {
        long long time_ns = 0;
        int rx_flags = 0;
        const int sr = read_iq(device, rx, rx_buffer, rx_flags, time_ns);
        if (sr <= 0) {
            continue;
        }
        if (!(rx_flags & SOAPY_SDR_HAS_TIME)) {
            std::cerr << "RX не вернул аппаратную временную метку. Проверьте драйвер SoapyPlutoSDR.\n";
            return false;
        }

        transmitter.generate_samples(tx_buffer, buffers_read, config.modulation);

        const long long tx_time = time_ns + (4 * 1000 * 1000LL);
        transmitter.pack_timestamp(tx_buffer, tx_time);

        if (dump_file.is_open()) {
            dump_file.write(reinterpret_cast<const char*>(tx_buffer.data()), tx_mtu * 2 * sizeof(int16_t));
        }

        if (buffers_read > 0) {
            const void* tx_buffs[] = { tx_buffer.data() };
            int tx_flags = SOAPY_SDR_HAS_TIME;
            const int st = SoapySDRDevice_writeStream(device, tx, tx_buffs, tx_mtu, &tx_flags, tx_time, TIMEOUT_US);
            if (static_cast<size_t>(st) != tx_mtu) {
                std::cerr << "\nTX Ошибка отправки: " << st << " (" << SoapySDRDevice_lastError() << ")\n";
            }
        }

        if (buffers_read % 100 == 0) {
            std::cout << "\r[TX] Непрерывная передача строки... Буферов отправлено: "
                      << buffers_read << " (пакетов: " << (buffers_read / TOTAL_CYCLE_BUFFERS)
                      << ") | [Ctrl+C для остановки]" << std::flush;
        }

        ++buffers_read;
    }

    std::cout << "\nПередано буферов: " << buffers_read << "\n";
    return true;
}

static bool run_rx(SoapySDRDevice* device, SoapySDRStream* rx,
                   AppConfig& config, const volatile std::sig_atomic_t& running) {
    const size_t rx_mtu = SoapySDRDevice_getStreamMTU(device, rx);
    std::cout << "Stream MTU - RX: " << rx_mtu << "\n";
    if (rx_mtu == 0) {
        std::cerr << "Некорректный размер буфера Pluto\n";
        return false;
    }

    std::vector<int16_t> rx_buffer(2 * rx_mtu, 0);
    drain_rx_stream(device, rx, rx_buffer);

    Receiver receiver(config.modulation);
    ImGuiViewer gui;
    const bool gui_enabled = gui.init("Adalm Pluto SDR - ImGui Dashboard (RX)");
    if (!gui_enabled) {
        std::cerr << "Предупреждение: ImGUI не удалось инициализировать, приёмник работает в консольном режиме.\n";
    }

    GuiData gui_data;
    gui_data.tx_bitstring = DEFAULT_TX_BITSTRING;

    std::ofstream dump_file("Rxdata.pcm", std::ios::binary);
    std::cout << "Запуск основного цикла работы (приём данных)...\n";

    size_t rx_samples = 0;
    size_t buffers_read = 0;

    while (running) {
        if (gui_enabled && gui.should_close()) {
            std::cout << "\nОкно ImGUI закрыто пользователем. Завершение работы...\n";
            break;
        }

        long long time_ns = 0;
        int flags = 0;
        const int sr = read_iq(device, rx, rx_buffer, flags, time_ns);
        if (sr <= 0) {
            if (gui_enabled) {
                gui.render(config, gui_data);
            }
            continue;
        }

        if (dump_file.is_open()) {
            dump_file.write(reinterpret_cast<const char*>(rx_buffer.data()), sr * 2 * sizeof(int16_t));
        }

        double rx_level = 0.0;
        const RxEvent rx_event = receiver.process(rx_buffer, rx_level);

        gui_data.level = rx_level;
        gui_data.burst_active = (rx_event == RxEvent::BURST_START || rx_event == RxEvent::BURST_ACTIVE);

        if (rx_event == RxEvent::BURST_START) {
            std::cout << "RX: начало пачки, RSSI: " << rx_level << ", отсчёт: " << rx_samples << "\n";
        } else if (rx_event == RxEvent::BURST_END) {
            std::cout << "RX: конец пачки, символов принято: " << receiver.get_symbol_count() << "\n";
            receiver.save_burst();
        }

        if (receiver.get_symbol_count() > 0) {
            gui_data.sym_i.assign(receiver.get_symbols_i().begin(), receiver.get_symbols_i().end());
            gui_data.sym_q.assign(receiver.get_symbols_q().begin(), receiver.get_symbols_q().end());
        }

        rx_samples += static_cast<size_t>(sr);
        ++buffers_read;

        if (gui_enabled) {
            if (gui_data.burst_active || gui_data.amp_history.empty() || rx_level > RX_MIN_LEVEL * 1.5) {
                gui_data.amp_history.clear();
                const size_t n_disp = std::min(size_t(500), static_cast<size_t>(sr));
                for (size_t i = 0; i < n_disp; ++i) {
                    const float real = static_cast<float>(rx_buffer[2 * i]);
                    const float imag = static_cast<float>(rx_buffer[2 * i + 1]);
                    gui_data.amp_history.push_back(std::hypot(real, imag));
                }
            }
            gui.render(config, gui_data);
        }
    }

    if (gui_enabled) {
        gui.cleanup();
    }

    std::cout << "\nПринято буферов: " << buffers_read << "\n";
    return true;
}

int run_pluto(AppConfig& config, const volatile std::sig_atomic_t& running) {
    std::cout << "========================================================\n";
    std::cout << "  Запуск SDR модуля: " << (config.mode == 0 ? "ПЕРЕДАТЧИК (TX)" : "ПРИЁМНИК (RX)") << "\n";
    std::cout << "  Устройство URI : " << config.uri << "\n";
    std::cout << "  Модуляция      : " << (config.modulation == ModType::BPSK ? "BPSK" : "QPSK") << "\n";
    std::cout << "  Частота TX     : " << config.tx_freq / 1e6 << " МГц, Gain: " << config.tx_gain << " дБ\n";
    std::cout << "  Частота RX     : " << config.rx_freq / 1e6 << " МГц, Gain: " << config.rx_gain << " дБ\n";
    std::cout << "  Sample Rate    : " << config.rate / 1e6 << " Мвыб/с\n";
    std::cout << "========================================================\n";

    SoapySDRKwargs args = {};
    const std::string period = std::to_string(PERIOD);
    SoapySDRKwargs_set(&args, "driver", "plutosdr");
    SoapySDRKwargs_set(&args, "uri", config.uri.c_str());
    SoapySDRKwargs_set(&args, "direct", "1");
    SoapySDRKwargs_set(&args, "timestamp_every", period.c_str());
    SoapySDRKwargs_set(&args, "loopback", "0");

    SoapySDRDevice* sdr = SoapySDRDevice_make(&args);
    if (sdr == nullptr) {
        SoapySDRKwargs_clear(&args);
        std::cerr << "Ошибка инициализации SDR устройства (" << config.uri << "): "
                  << SoapySDRDevice_lastError() << "\n";
        return EXIT_FAILURE;
    }

    const bool transmit = (config.mode == 0);
    if (!configure_direction(sdr, config, SOAPY_SDR_RX) ||
        (transmit && !configure_direction(sdr, config, SOAPY_SDR_TX))) {
        SoapySDRKwargs_clear(&args);
        SoapySDRDevice_unmake(sdr);
        return EXIT_FAILURE;
    }

    SoapySDRStream* rxStream = open_stream(sdr, SOAPY_SDR_RX, args);
    SoapySDRStream* txStream = (rxStream && transmit) ? open_stream(sdr, SOAPY_SDR_TX, args) : nullptr;
    SoapySDRKwargs_clear(&args);

    bool success = false;
    if (rxStream && (!transmit || txStream)) {
        success = transmit
            ? run_tx(sdr, rxStream, txStream, config, running)
            : run_rx(sdr, rxStream, config, running);
    }

    std::cout << "\nОстановка потоков и освобождение ресурсов...\n";
    if (txStream) close_stream(sdr, txStream);
    if (rxStream) close_stream(sdr, rxStream);
    SoapySDRDevice_unmake(sdr);

    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
