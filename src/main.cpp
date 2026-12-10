#include <csignal>
#include <cstdlib>

#include "config.hpp"
#include "pluto.hpp"

static volatile std::sig_atomic_t g_running = 1;

static void signal_handler(int) {
    g_running = 0;
}

int main(int argc, char** argv) {
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    AppConfig config;
    if (!config.parse(argc, argv)) {
        return EXIT_FAILURE;
    }

    return run_pluto(config, g_running);
}
