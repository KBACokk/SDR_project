#include <SoapySDR/Device.h>
#include <SoapySDR/Formats.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <complex.h>
#include <string.h>

#include "config.h"
#include "signal.h"

int main(int argc, char **argv)
{
    AppConfig Config;
    if (parse_config(&Config, argc, argv) != 0) {
        return EXIT_FAILURE;
    }

    SoapySDRKwargs args = {0};
    SoapySDRKwargs_set(&args, "driver", "plutosdr");
    SoapySDRKwargs_set(&args, "uri", Config.uri);
    SoapySDRKwargs_set(&args, "direct", "1");
    SoapySDRKwargs_set(&args, "timestamp_every", "1920");
    SoapySDRKwargs_set(&args, "loopback", "0");

    SoapySDRDevice *sdr = SoapySDRDevice_make(&args);
    SoapySDRKwargs_clear(&args);

    if (sdr == NULL) {
        printf("SoapySDRDevice_make fail: %s\n", SoapySDRDevice_lastError());
        return EXIT_FAILURE;
    }

    // Настройка RX 
    if (SoapySDRDevice_setSampleRate(sdr, SOAPY_SDR_RX, 0, Config.rate) != 0)
        printf("setSampleRate rx fail: %s\n", SoapySDRDevice_lastError());
    if (SoapySDRDevice_setFrequency(sdr, SOAPY_SDR_RX, 0, Config.rx_freq, NULL) != 0)
        printf("setFrequency rx fail: %s\n", SoapySDRDevice_lastError());
    if (SoapySDRDevice_setGain(sdr, SOAPY_SDR_RX, 0, Config.rx_gain) != 0)
        printf("setGain rx fail: %s\n", SoapySDRDevice_lastError());

    // Настройка TX 
    if (SoapySDRDevice_setSampleRate(sdr, SOAPY_SDR_TX, 0, Config.rate) != 0)
        printf("setSampleRate tx fail: %s\n", SoapySDRDevice_lastError());
    if (SoapySDRDevice_setFrequency(sdr, SOAPY_SDR_TX, 0, Config.tx_freq, NULL) != 0)
        printf("setFrequency tx fail: %s\n", SoapySDRDevice_lastError());
    if (SoapySDRDevice_setGain(sdr, SOAPY_SDR_TX, 0, Config.tx_gain) != 0)
        printf("setGain tx fail: %s\n", SoapySDRDevice_lastError());

    printf("TX несущая: %.3f МГц\n", SoapySDRDevice_getFrequency(sdr, SOAPY_SDR_TX, 0) / 1e6);
    printf("RX несущая: %.3f МГц\n", SoapySDRDevice_getFrequency(sdr, SOAPY_SDR_RX, 0) / 1e6);

    // Стримы
    size_t channels[] = {0};
    size_t channel_count = sizeof(channels) / sizeof(channels[0]);

    SoapySDRStream *rxStream = SoapySDRDevice_setupStream(
        sdr, SOAPY_SDR_RX, SOAPY_SDR_CS16, channels, channel_count, NULL);
    if (rxStream == NULL) {
        printf("setupStream rx fail: %s\n", SoapySDRDevice_lastError());
        SoapySDRDevice_unmake(sdr);
        return EXIT_FAILURE;
    }

    SoapySDRStream *txStream = SoapySDRDevice_setupStream(
        sdr, SOAPY_SDR_TX, SOAPY_SDR_CS16, channels, channel_count, NULL);
    if (txStream == NULL) {
        printf("setupStream tx fail: %s\n", SoapySDRDevice_lastError());
        SoapySDRDevice_closeStream(sdr, rxStream);
        SoapySDRDevice_unmake(sdr);
        return EXIT_FAILURE;
    }

    size_t rx_mtu = SoapySDRDevice_getStreamMTU(sdr, rxStream);
    size_t tx_mtu = SoapySDRDevice_getStreamMTU(sdr, txStream);
    printf("MTU - TX: %zu, RX: %zu\n", tx_mtu, rx_mtu);

    // Буферы
    int16_t *tx_buffer = malloc(2 * tx_mtu * sizeof(int16_t));
    int16_t *rx_buffer = malloc(2 * rx_mtu * sizeof(int16_t));
    if (!tx_buffer || !rx_buffer) {
        perror("malloc");
        free(tx_buffer);
        free(rx_buffer);
        SoapySDRDevice_closeStream(sdr, rxStream);
        SoapySDRDevice_closeStream(sdr, txStream);
        SoapySDRDevice_unmake(sdr);
        return EXIT_FAILURE;
    }

    size_t global_sample_index = 0;
    size_t rx_samples = 0;

    if (SoapySDRDevice_activateStream(sdr, rxStream, 0, 0, 0) != 0)
        printf("activateStream rx fail: %s\n", SoapySDRDevice_lastError());
    if (SoapySDRDevice_activateStream(sdr, txStream, 0, 0, 0) != 0)
        printf("activateStream tx fail: %s\n", SoapySDRDevice_lastError());

    printf("Start test...\n");
    const long timeoutUs = 400000;

    const char *current_file = (Config.mode == 0) ? "Txdata.pcm" : "Rxdata.pcm";
    FILE *dump_file = fopen(current_file, "wb");
    if (!dump_file) perror("fopen");

    long long last_time = 0;
    size_t iteration_count = 500;

    // Очистка буфера RX (дрейн начального мусора/задержки)
    for (size_t n = 0; n < 16; ) {
        void *rx_buffs[] = {rx_buffer};
        int flags = 0;
        long long t = 0;
        int sr = SoapySDRDevice_readStream(sdr, rxStream, rx_buffs, rx_mtu, &flags, &t, timeoutUs);
        if (sr < 0) continue;
        n++;
    }

    for (size_t buffers_read = 0; buffers_read < iteration_count; buffers_read++) {
        void *rx_buffs[] = {rx_buffer};
        int flags = 0;
        long long timeNs = 0;

        int sr = SoapySDRDevice_readStream(sdr, rxStream, rx_buffs, rx_mtu, &flags, &timeNs, timeoutUs);
        if (sr < 0) continue;

        printf("Buffer: %zu - Samples: %i, Flags: %i, Time: %lli, TimeDiff: %lli\n",
               buffers_read, sr, flags, timeNs, timeNs - last_time);
        last_time = timeNs;

        if (Config.mode == 1 && dump_file)
            fwrite(rx_buffer, sizeof(int16_t) * 2, (size_t)sr, dump_file);

        // === НАЧАЛО ПРИЕМНИКА: согласованный фильтр + децимация + детект пачки ===
        if (Config.mode == 1) {
            double rx_level = 0.0;
            RxEvent rx_event = rx_process(rx_buffer, (size_t)sr, &rx_level);

            if (rx_event == RX_EVENT_BURST_START)
                printf("RX: начало пачки, уровень %.1f, отсчёт %zu\n", rx_level, rx_samples);
            else if (rx_event == RX_EVENT_BURST_END)
                printf("RX: конец пачки, символов %zu\n", rx_get_symbols(NULL, NULL, 0));

            rx_samples += (size_t)sr;
        }

        // === ГЕНЕРАЦИЯ СИГНАЛА С ПАУЗАМИ ===
        generate_modulated_samples(tx_buffer, tx_mtu, buffers_read, MOD_QPSK);

        // Вычисляем время передачи: на 4 мс вперед относительно текущего RX timestamp
        long long tx_time = timeNs + (4 * 1000 * 1000LL);

        // === УПАКОВКА ВРЕМЕННЫХ МЕТОК ===
        pack_timestamp(tx_buffer, tx_time);

        if (Config.mode == 0 && dump_file)
            fwrite(tx_buffer, sizeof(int16_t) * 2, tx_mtu, dump_file);

        // Отправка TX-буфера
        if (buffers_read > 0) {
            void *tx_buffs[] = {tx_buffer};
            int tx_flags = SOAPY_SDR_HAS_TIME;

            int st = SoapySDRDevice_writeStream(sdr, txStream, (const void * const *)tx_buffs,
                                                tx_mtu, &tx_flags, tx_time, timeoutUs);
            if ((size_t)st != tx_mtu)
                printf("TX Failed: %i (%s)\n", st, SoapySDRDevice_lastError());
        }

        global_sample_index += tx_mtu;
    }

    if (dump_file) fclose(dump_file);

    SoapySDRDevice_deactivateStream(sdr, rxStream, 0, 0);
    SoapySDRDevice_deactivateStream(sdr, txStream, 0, 0);
    SoapySDRDevice_closeStream(sdr, rxStream);
    SoapySDRDevice_closeStream(sdr, txStream);
    SoapySDRDevice_unmake(sdr);

    free(tx_buffer);
    free(rx_buffer);

    printf("test complete!\n");
    return EXIT_SUCCESS;
}