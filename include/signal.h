#ifndef SIGNAL_H
#define SIGNAL_H

#include <stdint.h>
#include <stddef.h>

#define AMPLITUDE 2000
#define PERIOD 1920
#define SPS 16
#define HALF_PERIOD (PERIOD / 2)
#define BURST_LENGTH_BUFFERS 10
#define GAP_LENGTH_BUFFERS 10
#define TOTAL_CYCLE_BUFFERS (BURST_LENGTH_BUFFERS + GAP_LENGTH_BUFFERS)

// Параметры формирующего (TX) / согласованного (RX) фильтра
// (корень из приподнятого косинуса, RRC)
#define RRC_SPAN 6           // длина импульсной характеристики в символах в каждую сторону
#define RRC_BETA 0.35        // коэффициент скругления
#define RRC_TAPS (2 * RRC_SPAN * SPS + 1)

// Начало приёмника
#define RX_SYMBOL_BUF_SIZE 4096
#define RX_DETECT_RATIO 4.0  // превышение уровня над шумом для детекта пачки
#define RX_MIN_LEVEL 30.0    // нижняя граница порога (отсчёты АЦП)

typedef enum {
    MOD_BPSK,
    MOD_QPSK
} ModType;

typedef enum {
    RX_EVENT_NONE = 0,     // ничего не произошло
    RX_EVENT_BURST_START,  // обнаружено начало пачки
    RX_EVENT_BURST_ACTIVE, // пачка продолжается
    RX_EVENT_BURST_END     // пачка закончилась
} RxEvent;

// Передатчик: биты -> модуляция -> upsampling -> свёртка
void generate_modulated_samples(int16_t *tx_buffer, size_t tx_mtu, size_t buffers_read, ModType mod);
void pack_timestamp(int16_t *tx_buffer, long long tx_time);

// Начало приёмника: согласованный фильтр -> децимация до символов -> детект пачки
RxEvent rx_process(const int16_t *rx_buffer, size_t rx_mtu, double *level_out);
size_t  rx_get_symbols(int16_t *out_i, int16_t *out_q, size_t capacity);
void    rx_reset(void);

#endif // SIGNAL_H
