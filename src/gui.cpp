#include "gui.hpp"
#include "config.hpp"
#include "imgui.h"
#include "imgui_impl_opengl3.h"

#ifdef _WIN32
#include "imgui_impl_win32.h"
#include <windows.h>
#include <GL/gl.h>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_SIZE:
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

#else
#include "imgui_impl_glfw.h"
#include <GLFW/glfw3.h>
#endif

#include <iostream>
#include <cmath>
#include <algorithm>
#include <cstdio>

static void setup_theme() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding    = 6.0f;
    style.ChildRounding     = 5.0f;
    style.FrameRounding     = 4.0f;
    style.PopupRounding     = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.GrabRounding      = 3.0f;
    style.TabRounding       = 4.0f;

    style.WindowPadding     = ImVec2(10.0f, 10.0f);
    style.FramePadding      = ImVec2(6.0f, 4.0f);
    style.ItemSpacing       = ImVec2(8.0f, 6.0f);
    style.ItemInnerSpacing  = ImVec2(6.0f, 4.0f);

    ImVec4* colors = style.Colors;
    // Основной серый цвет рабочего окна
    colors[ImGuiCol_WindowBg]             = ImVec4(0.20f, 0.21f, 0.23f, 1.00f);
    colors[ImGuiCol_ChildBg]              = ImVec4(0.16f, 0.17f, 0.19f, 1.00f);
    colors[ImGuiCol_PopupBg]              = ImVec4(0.22f, 0.23f, 0.25f, 0.98f);
    colors[ImGuiCol_Border]               = ImVec4(0.32f, 0.34f, 0.38f, 0.70f);
    colors[ImGuiCol_BorderShadow]         = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

    colors[ImGuiCol_FrameBg]              = ImVec4(0.13f, 0.14f, 0.15f, 1.00f);
    colors[ImGuiCol_FrameBgHovered]       = ImVec4(0.25f, 0.27f, 0.30f, 1.00f);
    colors[ImGuiCol_FrameBgActive]        = ImVec4(0.30f, 0.32f, 0.36f, 1.00f);

    colors[ImGuiCol_TitleBg]              = ImVec4(0.15f, 0.16f, 0.18f, 1.00f);
    colors[ImGuiCol_TitleBgActive]        = ImVec4(0.18f, 0.19f, 0.22f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed]     = ImVec4(0.15f, 0.16f, 0.18f, 0.75f);
    colors[ImGuiCol_MenuBarBg]            = ImVec4(0.18f, 0.19f, 0.21f, 1.00f);

    colors[ImGuiCol_ScrollbarBg]          = ImVec4(0.14f, 0.15f, 0.16f, 0.60f);
    colors[ImGuiCol_ScrollbarGrab]        = ImVec4(0.35f, 0.37f, 0.40f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.42f, 0.45f, 0.49f, 1.00f);
    colors[ImGuiCol_ScrollbarGrabActive]  = ImVec4(0.50f, 0.53f, 0.58f, 1.00f);

    colors[ImGuiCol_Button]               = ImVec4(0.27f, 0.29f, 0.33f, 1.00f);
    colors[ImGuiCol_ButtonHovered]        = ImVec4(0.34f, 0.37f, 0.42f, 1.00f);
    colors[ImGuiCol_ButtonActive]         = ImVec4(0.40f, 0.44f, 0.50f, 1.00f);

    colors[ImGuiCol_CheckMark]            = ImVec4(0.30f, 0.85f, 0.45f, 1.00f);
    colors[ImGuiCol_SliderGrab]           = ImVec4(0.40f, 0.44f, 0.50f, 1.00f);
    colors[ImGuiCol_SliderGrabActive]     = ImVec4(0.50f, 0.55f, 0.62f, 1.00f);

    colors[ImGuiCol_Header]               = ImVec4(0.26f, 0.28f, 0.32f, 1.00f);
    colors[ImGuiCol_HeaderHovered]        = ImVec4(0.33f, 0.36f, 0.41f, 1.00f);
    colors[ImGuiCol_HeaderActive]         = ImVec4(0.38f, 0.42f, 0.48f, 1.00f);

    colors[ImGuiCol_Separator]            = ImVec4(0.30f, 0.32f, 0.36f, 1.00f);
    colors[ImGuiCol_SeparatorHovered]     = ImVec4(0.40f, 0.44f, 0.50f, 1.00f);
    colors[ImGuiCol_SeparatorActive]      = ImVec4(0.50f, 0.55f, 0.62f, 1.00f);

    colors[ImGuiCol_Text]                 = ImVec4(0.92f, 0.93f, 0.95f, 1.00f);
    colors[ImGuiCol_TextDisabled]         = ImVec4(0.55f, 0.58f, 0.62f, 1.00f);

    // Графики: зелёный и оранжевый
    colors[ImGuiCol_PlotLines]            = ImVec4(0.25f, 0.90f, 0.45f, 1.00f);
    colors[ImGuiCol_PlotLinesHovered]     = ImVec4(0.35f, 0.98f, 0.55f, 1.00f);
    colors[ImGuiCol_PlotHistogram]        = ImVec4(1.00f, 0.62f, 0.18f, 1.00f);
    colors[ImGuiCol_PlotHistogramHovered] = ImVec4(1.00f, 0.72f, 0.28f, 1.00f);
}

static void setup_fonts() {
    ImGuiIO& io = ImGui::GetIO();
    const ImWchar* ranges = io.Fonts->GetGlyphRangesCyrillic();

    const char* font_candidates[] = {
        "fonts/arial.ttf",
        "../fonts/arial.ttf",
        "../../fonts/arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/ubuntu/Ubuntu-R.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
        "/usr/share/fonts/truetype/roboto/Roboto-Regular.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\arial.ttf",
        "C:\\Windows\\Fonts\\tahoma.ttf"
    };

    ImFont* font = nullptr;
    for (const char* path : font_candidates) {
        FILE* f = fopen(path, "rb");
        if (f) {
            fclose(f);
            font = io.Fonts->AddFontFromFileTTF(path, 16.0f, nullptr, ranges);
            if (font) {
                std::cout << "[GUI] Успешно загружен шрифт с поддержкой кириллицы: " << path << std::endl;
                break;
            }
        }
    }
    if (!font) {
        std::cerr << "[GUI] Внимание: Шрифт с кириллицей не найден, используется шрифт по умолчанию." << std::endl;
        io.Fonts->AddFontDefault();
    }
}

ImGuiViewer::ImGuiViewer() = default;

ImGuiViewer::~ImGuiViewer() {
    cleanup();
}

bool ImGuiViewer::init(const std::string& title, int width, int height) {
#ifdef _WIN32
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, L"PlutoImGuiClass", nullptr };
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowW(wc.lpszClassName, L"Adalm Pluto SDR - ImGui Dashboard",
                              WS_OVERLAPPEDWINDOW, 100, 100, width, height, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return false;

    HDC hdc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    int format = ChoosePixelFormat(hdc, &pfd);
    SetPixelFormat(hdc, format, &pfd);
    HGLRC hglrc = wglCreateContext(hdc);
    wglMakeCurrent(hdc, hglrc);

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    m_hwnd = (void*)hwnd;
    m_hdc = (void*)hdc;
    m_hglrc = (void*)hglrc;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    setup_theme();
    setup_fonts();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplOpenGL3_Init();
    return true;

#else
    if (!glfwInit()) return false;
    GLFWwindow* window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
    if (!window) {
        glfwTerminate();
        return false;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    setup_theme();
    setup_fonts();

    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 130");

    m_window = window;
    return true;
#endif
}

bool ImGuiViewer::should_close() const {
#ifdef _WIN32
    return m_should_close;
#else
    return m_window ? glfwWindowShouldClose(m_window) : true;
#endif
}

void ImGuiViewer::poll_events() {
#ifdef _WIN32
    MSG msg;
    while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
        if (msg.message == WM_QUIT) {
            m_should_close = true;
        }
    }
#else
    if (m_window) glfwPollEvents();
#endif
}

void ImGuiViewer::render(AppConfig& config, GuiData& data) {
    poll_events();

#ifdef _WIN32
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
#else
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();
#endif

    // Основное окно на весь экран (макет с учебной доски: Настройки слева, Графики справа)
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos);
    ImGui::SetNextWindowSize(viewport->Size);
    ImGuiWindowFlags window_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings;

    ImGui::Begin("MainDockWindow", nullptr, window_flags);

    // Делим окно на 2 части: слева Настройки (320px), справа Графики
    ImGui::Columns(2, "MainColumns", true);
    ImGui::SetColumnWidth(0, 320.0f);

    // =======================================================================
    // ЛЕВАЯ ПАНЕЛЬ: НАСТРОЙКИ (как на доске)
    // =======================================================================
    ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "=== Настройки ===");
    ImGui::Separator();
    ImGui::Spacing();

    const char* modes[] = { "0: Передатчик (TX)", "1: Приёмник (RX)" };
    if (ImGui::Combo("Режим работы", &config.mode, modes, IM_ARRAYSIZE(modes))) {
        if (config.mode == 0) {
            config.uri = "usb:1.11.5";
            config.tx_freq = 800e6;
            config.rx_freq = 750e6;
        } else {
            config.uri = "usb:1.13.5";
            config.tx_freq = 750e6;
            config.rx_freq = 800e6;
        }
    }

    static char uri_buf[128];
    snprintf(uri_buf, sizeof(uri_buf), "%s", config.uri.c_str());
    if (ImGui::InputText("SDR URI", uri_buf, sizeof(uri_buf))) {
        config.uri = uri_buf;
    }

    float tx_mhz = static_cast<float>(config.tx_freq / 1e6);
    if (ImGui::SliderFloat("TX Частота (МГц)", &tx_mhz, 325.0f, 3800.0f, "%.1f")) {
        config.tx_freq = tx_mhz * 1e6;
    }

    float rx_mhz = static_cast<float>(config.rx_freq / 1e6);
    if (ImGui::SliderFloat("RX Частота (МГц)", &rx_mhz, 325.0f, 3800.0f, "%.1f")) {
        config.rx_freq = rx_mhz * 1e6;
    }

    float rate_msps = static_cast<float>(config.rate / 1e6);
    ImGui::InputFloat("Частота дискр. (Мвыб/с)", &rate_msps, 0.1f, 1.0f, "%.2f");

    float tx_gain_f = static_cast<float>(config.tx_gain);
    if (ImGui::SliderFloat("TX Усиление (дБ)", &tx_gain_f, -80.0f, 0.0f, "%.1f")) {
        config.tx_gain = tx_gain_f;
    }

    float rx_gain_f = static_cast<float>(config.rx_gain);
    if (ImGui::SliderFloat("RX Усиление (дБ)", &rx_gain_f, 0.0f, 60.0f, "%.1f")) {
        config.rx_gain = rx_gain_f;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored(ImVec4(0.4f, 0.8f, 1.0f, 1.0f), "Битовая последовательность TX:");

    static char bit_buf[1024];
    if (bit_buf[0] == '\0' && !data.tx_bitstring.empty()) {
        snprintf(bit_buf, sizeof(bit_buf), "%s", data.tx_bitstring.c_str());
    }
    if (ImGui::InputTextMultiline("##TXBits", bit_buf, sizeof(bit_buf), ImVec2(-1, 80))) {
        data.tx_bitstring = bit_buf;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Text("Статус приёмника: %s", data.burst_active ? "ПРИЁМ ПАЧКИ (BURST)" : "ОЖИДАНИЕ");
    ImGui::Text("Уровень сигнала (RSSI): %.2f", data.level);
    ImGui::Text("Символов извлечено: %zu", data.sym_i.size());

    ImGui::NextColumn();

    // =======================================================================
    // ПРАВАЯ ПАНЕЛЬ: ГРАФИКИ (Amp vs t и I vs Q)
    // =======================================================================
    ImGui::TextColored(ImVec4(0.2f, 1.0f, 0.6f, 1.0f), "=== Графики ===");
    ImGui::Separator();
    ImGui::Spacing();

    // Внутри правой панели размещаем 2 графика рядом
    float content_w = ImGui::GetContentRegionAvail().x;
    float plot_w = (content_w - 20.0f) * 0.5f;
    float plot_h = 320.0f;

    ImGui::BeginChild("PlotAmp", ImVec2(plot_w, plot_h + 40.0f), true);
    ImGui::TextColored(ImVec4(0.25f, 0.90f, 0.45f, 1.0f), "Осциллограмма: Amp vs t");
    if (!data.amp_history.empty()) {
        float max_amp = 100.0f;
        for (float v : data.amp_history) {
            if (v > max_amp) max_amp = v;
        }
        float scale_max = max_amp * 1.15f;

        ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(0.25f, 0.90f, 0.45f, 1.0f));
        ImGui::PlotLines("##Amp_t", data.amp_history.data(), static_cast<int>(data.amp_history.size()),
                         0, nullptr, 0.0f, scale_max, ImVec2(plot_w - 20.0f, plot_h - 40.0f));
        ImGui::PopStyleColor();
    } else {
        ImGui::TextColored(ImVec4(0.60f, 0.65f, 0.70f, 1.0f), "\nОжидание входных отсчётов...");
    }
    ImGui::EndChild();

    ImGui::SameLine();

    ImGui::BeginChild("PlotConstellation", ImVec2(plot_w, plot_h + 40.0f), true);
    ImGui::TextColored(ImVec4(1.00f, 0.62f, 0.18f, 1.0f), "Созвездие: I vs Q");

    // Рисуем координатные оси и точки созвездия
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float sz = plot_h - 40.0f;
    if (sz > plot_w - 20.0f) sz = plot_w - 20.0f;

    ImVec2 center(p0.x + sz * 0.5f, p0.y + sz * 0.5f);

    // Фон графика
    draw_list->AddRectFilled(p0, ImVec2(p0.x + sz, p0.y + sz), IM_COL32(24, 26, 29, 255));
    draw_list->AddRect(p0, ImVec2(p0.x + sz, p0.y + sz), IM_COL32(65, 70, 80, 255));

    // Центральные координатные оси (тонкие аккуратные линии без стрелок и подписей)
    draw_list->AddLine(ImVec2(center.x, p0.y), ImVec2(center.x, p0.y + sz), IM_COL32(75, 85, 100, 180), 1.0f);
    draw_list->AddLine(ImVec2(p0.x, center.y), ImVec2(p0.x + sz, center.y), IM_COL32(75, 85, 100, 180), 1.0f);

    // Отрисовка точек созвездия (оранжевый цвет вместо красного)
    size_t n_dots = std::min(data.sym_i.size(), data.sym_q.size());
    float max_val = 1000.0f;
    for (size_t k = 0; k < n_dots; ++k) {
        max_val = std::max(max_val, std::max(std::abs(data.sym_i[k]), std::abs(data.sym_q[k])));
    }
    float scale = (sz * 0.5f * 0.85f) / max_val;

    for (size_t k = 0; k < n_dots; ++k) {
        float pt_x = center.x + data.sym_q[k] * scale; // ось Q по горизонтали
        float pt_y = center.y - data.sym_i[k] * scale; // ось I по вертикали
        draw_list->AddCircleFilled(ImVec2(pt_x, pt_y), 3.0f, IM_COL32(255, 140, 25, 235));
    }

    ImGui::Dummy(ImVec2(sz, sz));
    ImGui::EndChild();

    ImGui::Columns(1);
    ImGui::End();

    // Отрисовка кадра
    ImGui::Render();

#ifdef _WIN32
    HWND hwnd = (HWND)m_hwnd;
    RECT rect;
    GetClientRect(hwnd, &rect);
    glViewport(0, 0, rect.right - rect.left, rect.bottom - rect.top);
    glClearColor(0.20f, 0.21f, 0.23f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SwapBuffers((HDC)m_hdc);
#else
    GLFWwindow* window = (GLFWwindow*)m_window;
    int dw, dh;
    glfwGetFramebufferSize(window, &dw, &dh);
    glViewport(0, 0, dw, dh);
    glClearColor(0.20f, 0.21f, 0.23f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    glfwSwapBuffers(window);
#endif
}

void ImGuiViewer::cleanup() {
#ifdef _WIN32
    if (m_hglrc) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext((HGLRC)m_hglrc);
        ReleaseDC((HWND)m_hwnd, (HDC)m_hdc);
        DestroyWindow((HWND)m_hwnd);
        UnregisterClassW(L"PlutoImGuiClass", GetModuleHandle(nullptr));
        m_hglrc = nullptr;
        m_hdc = nullptr;
        m_hwnd = nullptr;
    }
#else
    if (m_window) {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        glfwDestroyWindow((GLFWwindow*)m_window);
        glfwTerminate();
        m_window = nullptr;
    }
#endif
}
