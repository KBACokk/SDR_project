#ifndef CONFIG_H
#define CONFIG_H

typedef struct {
    int    mode;
    char   uri[128];
    double tx_freq;
    double rx_freq;
    double rate;
    double tx_gain;
    double rx_gain;
} AppConfig;

int parse_config(AppConfig *config, int argc, char **argv);

#endif // CONFIG_H