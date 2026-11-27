#pragma once

#include <vector>
#include <string>
#include <cstdint>

struct GuiData {
    std::vector<float> amp_history; // Амплитуда во времени: Amp vs t
    std::vector<float> sym_i;       // Символы: I
    std::vector<float> sym_q;       // Символы: Q
    double             level = 0.0;
    bool               burst_active = false;
    std::string        tx_bitstring;
};

class ImGuiViewer {
public:
    ImGuiViewer();
    ~ImGuiViewer();

    bool init(const std::string& title = "Adalm Pluto SDR - ImGui Dashboard", int width = 1100, int height = 650);
    bool should_close() const;
    void poll_events();
    void render(class AppConfig& config, GuiData& data);
    void cleanup();

private:
#ifdef _WIN32
    void* m_hwnd = nullptr;
    void* m_hdc = nullptr;
    void* m_hglrc = nullptr;
    bool  m_should_close = false;
#else
    struct GLFWwindow* m_window = nullptr;
#endif
};
