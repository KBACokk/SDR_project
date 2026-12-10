#pragma once

#include <csignal>
#include "config.hpp"

int run_pluto(AppConfig& config, const volatile std::sig_atomic_t& running);
