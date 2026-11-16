#include "signal.h"
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// 1. Генератор битов (PRBS-7)
static uint8_t get_prbs_bit(void) {
    static uint8_t lfsr = 0x5A; // ненулевой seed
    uint8_t new_bit = ((lfsr >> 6) ^ (lfsr >> 5)) & 1;
    lfsr = (uint8_t)((lfsr << 1) | new_bit) & 0x7F;
    return new_bit;
}

// ---------------------------------------------------------------------------
// Свёртка: формирующий RRC-фильтр.
// В TX он формирует спектр (после вставки нулей),
// в RX он же используется как согласованный фильтр.
// ---------------------------------------------------------------------------
static float s_taps[RRC_TAPS];
static int   s_taps_ready = 0;

typedef struct {
    float  hist_i[RRC_TAPS];
    float  hist_q[RRC_TAPS];
    size_t pos;
} FirState;

static FirState s_tx_fir;   // состояние фильтра передатчика
static FirState s_rx_fir;   // состояние фильтра приёмника

static void fir_reset(FirState *fir)
{
    memset(fir, 0, sizeof(*fir));
}

// Расчёт импульсной характеристики RRC и её нормировка
static void init_rrc_taps(void)
{
    const double beta   = RRC_BETA;
    const int    center = RRC_SPAN * SPS;

    for (int k = 0; k < RRC_TAPS; ++k) {
        double t = (double)(k - center) / (double)SPS;  // время в символах
        double h;

        if (fabs(t) < 1e-9) {
            // Пик фильтра
            h = 1.0 - beta + 4.0 * beta / M_PI;
        } else if (fabs(fabs(t) - 1.0 / (4.0 * beta)) < 1e-6) {
            // Точки разрыва формулы t = +-1/(4*beta)
            h = beta / sqrt(2.0) *
                ((1.0 + 2.0 / M_PI) * sin(M_PI / (4.0 * beta)) +
                 (1.0 - 2.0 / M_PI) * cos(M_PI / (4.0 * beta)));
        } else {
            double den = M_PI * t * (1.0 - (4.0 * beta * t) * (4.0 * beta * t));
            h = (sin(M_PI * t * (1.0 - beta)) +
                 4.0 * beta * t * cos(M_PI * t * (1.0 + beta))) / den;
        }

        s_taps[k] = (float)h;
    }

    // Нормировка по энергии: sum(h^2) = 1.
    // При вставке нулей это сохраняет среднюю мощность сигнала.
    double energy = 0.0;
    for (int k = 0; k < RRC_TAPS; ++k)
        energy += (double)s_taps[k] * (double)s_taps[k];
    energy = sqrt(energy);

    for (int k = 0; k < RRC_TAPS; ++k)
        s_taps[k] = (float)(s_taps[k] / energy);

    s_taps_ready = 1;
}

static int16_t clamp_i16(float v)
{
    if (v > 32767.0f)  return 32767;
    if (v < -32768.0f) return -32768;
    return (int16_t)(v + (v >= 0.0f ? 0.5f : -0.5f));
}

// Один отсчёт свёртки: y[n] = sum_k h[k] * x[n - k]
static void fir_push(FirState *fir, float in_i, float in_q, float *out_i, float *out_q)
{
    size_t idx = fir->pos;

    fir->hist_i[idx] = in_i;
    fir->hist_q[idx] = in_q;

    float acc_i = 0.0f;
    float acc_q = 0.0f;

    for (size_t k = 0; k < RRC_TAPS; ++k) {
        acc_i += s_taps[k] * fir->hist_i[idx];
        acc_q += s_taps[k] * fir->hist_q[idx];
        idx = (idx == 0) ? (RRC_TAPS - 1) : (idx - 1);
    }

    fir->pos = (fir->pos + 1 == RRC_TAPS) ? 0 : fir->pos + 1;

    *out_i = acc_i;
    *out_q = acc_q;
}

// 2. Модуляция (BPSK, QPSK) + 3. Upsampling (вставка нулей) + 4. Свёртка
void generate_modulated_samples(int16_t *tx_buffer, size_t tx_mtu, size_t buffers_read, ModType mod)
{
    size_t cycle_pos = buffers_read % TOTAL_CYCLE_BUFFERS;
    int is_burst = (cycle_pos < BURST_LENGTH_BUFFERS);

    // Сохраняем состояние счетчика отсчетов между вызовами буферов
    static size_t sample_in_symbol = 0;

    const int16_t QPSK_VAL = (int16_t)(AMPLITUDE * 0.7071);

    if (!s_taps_ready) init_rrc_taps();

    for (size_t n = 0; n < tx_mtu; ++n) {
        float cur_i = 0.0f;
        float cur_q = 0.0f;

        // В начале каждого символа генерируем дельта-импульс
        if (is_burst && sample_in_symbol == 0) {
            if (mod == MOD_BPSK) {
                // 1 бит на символ
                uint8_t bit = get_prbs_bit();
                cur_i = bit ? -AMPLITUDE : AMPLITUDE;
                cur_q = 0.0f;
            } else if (mod == MOD_QPSK) {
                // 2 бита на символ
                uint8_t b0 = get_prbs_bit();
                uint8_t b1 = get_prbs_bit();
                cur_i = b0 ? -QPSK_VAL : QPSK_VAL;
                cur_q = b1 ? -QPSK_VAL : QPSK_VAL;
            }
        }
        // === 3. UPSAMPLING: все остальные (SPS - 1) отсчётов — нули ===

        // === 4. СВЁРТКА: каждый отсчёт проходит через формирующий фильтр ===
        // (во время паузы на вход подаются нули, поэтому хвост фильтра дозвучивает)
        float y_i, y_q;
        fir_push(&s_tx_fir, cur_i, cur_q, &y_i, &y_q);

        // Запись в буфер формата CS16 (I, Q)
        tx_buffer[2 * n]     = clamp_i16(y_i);
        tx_buffer[2 * n + 1] = clamp_i16(y_q);

        // Сдвигаем фазу внутри символа
        sample_in_symbol++;
        if (sample_in_symbol >= SPS) {
            sample_in_symbol = 0;
        }
    }
}

// ---------------------------------------------------------------------------
// НАЧАЛО ПРИЁМНИКА
// Согласованный фильтр -> оценка символьной фазы -> децимация до символов
// -> детект пачки по уровню
// ---------------------------------------------------------------------------
#define RX_SYMBOLS_PER_BUFFER 4096   // максимум символов из одного буфера
#define RX_CHUNK 8192                // размер блока обработки, отсчётов

typedef struct {
    double  noise;    // оценка уровня шума (обновляется вне пачек)
    int     burst;    // признак активной пачки
    size_t  nsym;     // накоплено символов текущей пачки
    size_t  phase;    // текущая фаза внутри символа (0..SPS-1)
    double  energy[SPS];  // накопленная энергия по фазам (для тактовой синхронизации)
    double  energy2[SPS]; // накопленный квадрат энергии (для дисперсии)
    size_t  cnt[SPS];     // число отсчётов в каждой фазе
    int16_t sym_i[RX_SYMBOL_BUF_SIZE];
    int16_t sym_q[RX_SYMBOL_BUF_SIZE];
} RxState;

static RxState s_rx;

void rx_reset(void)
{
    memset(&s_rx, 0, sizeof(s_rx));
    fir_reset(&s_rx_fir);
}

RxEvent rx_process(const int16_t *rx_buffer, size_t rx_mtu, double *level_out)
{
    static float   filt_i[RX_CHUNK];
    static float   filt_q[RX_CHUNK];
    static int16_t sym_i[RX_SYMBOLS_PER_BUFFER];
    static int16_t sym_q[RX_SYMBOLS_PER_BUFFER];

    if (!s_taps_ready) init_rrc_taps();

    size_t nsym    = 0;    // символов, извлечённых из этого буфера
    double mag_sum = 0.0;  // сумма модулей символов (для оценки уровня)

    for (size_t base = 0; base < rx_mtu; base += RX_CHUNK) {
        size_t m = rx_mtu - base;
        if (m > RX_CHUNK) m = RX_CHUNK;

        // --- 1. Согласованный фильтр (свёртка) + энергия по фазам ---
        size_t ph = s_rx.phase;
        for (size_t n = 0; n < m; ++n) {
            float y_i, y_q;
            fir_push(&s_rx_fir, (float)rx_buffer[2 * (base + n)],
                     (float)rx_buffer[2 * (base + n) + 1], &y_i, &y_q);

            filt_i[n] = y_i;
            filt_q[n] = y_q;

            double mag2 = (double)y_i * (double)y_i + (double)y_q * (double)y_q;

            s_rx.energy[ph]  += mag2;
            s_rx.energy2[ph] += mag2 * mag2;
            s_rx.cnt[ph]++;

            ph = (ph + 1 == SPS) ? 0 : ph + 1;
        }

        // --- 2. Оценка символьной фазы: минимум дисперсии энергии ---
        // На моменте символа энергия почти постоянна, между символами — «гуляет».
        size_t best     = 0;
        double best_val = -1.0;
        for (size_t p = 0; p < SPS; ++p) {
            if (!s_rx.cnt[p]) continue;
            double mean  = s_rx.energy[p] / (double)s_rx.cnt[p];
            double mean2 = s_rx.energy2[p] / (double)s_rx.cnt[p];
            double var   = mean2 - mean * mean;
            if (best_val < 0.0 || var < best_val) { best_val = var; best = p; }
        }

        // --- 3. Децимация до символьной частоты на найденной фазе ---
        ph = s_rx.phase;
        for (size_t n = 0; n < m; ++n) {
            if (ph == best) {
                if (nsym < RX_SYMBOLS_PER_BUFFER) {
                    sym_i[nsym] = clamp_i16(filt_i[n]);
                    sym_q[nsym] = clamp_i16(filt_q[n]);
                }
                mag_sum += sqrt((double)filt_i[n] * (double)filt_i[n] +
                                (double)filt_q[n] * (double)filt_q[n]);
                nsym++;
            }
            ph = (ph + 1 == SPS) ? 0 : ph + 1;
        }
        s_rx.phase = ph;
    }

    double level = (nsym > 0) ? (mag_sum / (double)nsym) : 0.0;
    if (level_out) *level_out = level;

    // Порог: превышение над шумом, но не ниже абсолютного минимума
    double threshold = s_rx.noise * RX_DETECT_RATIO;
    if (threshold < RX_MIN_LEVEL) threshold = RX_MIN_LEVEL;

    int active = (level > threshold);
    RxEvent ev = RX_EVENT_NONE;

    if (active && !s_rx.burst) {
        s_rx.burst = 1;
        s_rx.nsym  = 0;
        ev = RX_EVENT_BURST_START;

        // Новая пачка — заново оцениваем символьную фазу
        memset(s_rx.energy, 0, sizeof(s_rx.energy));
        memset(s_rx.energy2, 0, sizeof(s_rx.energy2));
        memset(s_rx.cnt, 0, sizeof(s_rx.cnt));
    } else if (active && s_rx.burst) {
        ev = RX_EVENT_BURST_ACTIVE;
    } else if (!active && s_rx.burst) {
        s_rx.burst = 0;
        ev = RX_EVENT_BURST_END;
    }

    if (!s_rx.burst) {
        // Оценку шума обновляем только вне пачки
        s_rx.noise = s_rx.noise * 0.9 + level * 0.1;
    }

    // Копим символы только активной пачки
    if (active) {
        size_t room = (s_rx.nsym < RX_SYMBOL_BUF_SIZE)
                      ? (RX_SYMBOL_BUF_SIZE - s_rx.nsym) : 0;
        size_t take = (nsym < room) ? nsym : room;

        for (size_t k = 0; k < take; ++k) {
            s_rx.sym_i[s_rx.nsym + k] = sym_i[k];
            s_rx.sym_q[s_rx.nsym + k] = sym_q[k];
        }
        s_rx.nsym += take;
    }

    return ev;
}

size_t rx_get_symbols(int16_t *out_i, int16_t *out_q, size_t capacity)
{
    size_t n = s_rx.nsym;
    if (n > RX_SYMBOL_BUF_SIZE) n = RX_SYMBOL_BUF_SIZE;

    if (out_i && out_q) {
        if (n > capacity) n = capacity;
        memcpy(out_i, s_rx.sym_i, n * sizeof(int16_t));
        memcpy(out_q, s_rx.sym_q, n * sizeof(int16_t));
    }

    return n;
}

void pack_timestamp(int16_t *tx_buffer, long long tx_time)
{
    tx_buffer[0] = (int16_t)0xFFFF;
    tx_buffer[1] = (int16_t)0xFFFF;

    for (size_t i = 0; i < 8; i++) {
        uint8_t tx_time_byte = (tx_time >> (i * 8)) & 0xFF;
        tx_buffer[2 + i] = (int16_t)(tx_time_byte << 4);
    }

    tx_buffer[10] = (int16_t)0xFFFF;
    tx_buffer[11] = (int16_t)0xFFFF;
}
