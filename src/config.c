#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int parse_config(AppConfig *config, int argc, char **argv)
{
    if (argc < 2) {
        printf("Необходимо указать аргумент: 1 - Rx, 0 - Tx\n");
        return -1;
    }

    if (atoi(argv[1]) == 0) {
        config->mode    = 0;
        config->rx_freq = 750e6;
        config->tx_freq = 800e6;
        config->rate    = 1e6;
        config->tx_gain = -40.;
        config->rx_gain = 30.;
        strcpy(config->uri, "usb:1.11.5");
    } else {
        config->mode    = 1;
        config->rx_freq = 800e6;
        config->tx_freq = 750e6;
        config->rate    = 1e6;
        config->tx_gain = -40.;
        config->rx_gain = 30.;
        strcpy(config->uri, "usb:1.13.5");
    }

    return 0;
}