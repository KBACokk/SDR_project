cmake_minimum_required(VERSION 3.16)
project(PlutoSDR CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Поиск библиотеки SoapySDR (через CMake Config или PkgConfig)
find_package(SoapySDR QUIET)
if(NOT SoapySDR_FOUND)
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(SoapySDR SoapySDR)
    endif()
endif()

if(NOT SoapySDR_FOUND)
    message(FATAL_ERROR
        "\n========================================================================\n"
        "  ОШИБКА: Библиотека SoapySDR не найдена в системе!\n"
        "  Установите необходимые пакеты в WSL командой:\n"
        "    sudo apt update && sudo apt install -y libsoapysdr-dev soapysdr-module-all\n"
        "========================================================================\n"
    )
endif()

# Включаемые директории
include_directories(
    ${PROJECT_SOURCE_DIR}/include
    ${PROJECT_SOURCE_DIR}/imgui
    ${PROJECT_SOURCE_DIR}/imgui/backends
    ${SoapySDR_INCLUDE_DIRS}
)

# Исходные файлы проекта C++ и Dear ImGui
set(SOURCE_FILES
    src/main.cpp
    src/config.cpp
    src/signal.cpp
    src/gui.cpp
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_tables.cpp
    imgui/imgui_widgets.cpp
    imgui/backends/imgui_impl_opengl3.cpp
)

if(WIN32)
    list(APPEND SOURCE_FILES imgui/backends/imgui_impl_win32.cpp)
else()
    list(APPEND SOURCE_FILES imgui/backends/imgui_impl_glfw.cpp)
endif()

add_executable(main ${SOURCE_FILES})

# Копирование директории со шрифтами в папку сборки
if(EXISTS ${PROJECT_SOURCE_DIR}/fonts)
    file(COPY ${PROJECT_SOURCE_DIR}/fonts DESTINATION ${CMAKE_CURRENT_BINARY_DIR})
endif()

target_link_libraries(main PRIVATE ${SoapySDR_LIBRARIES})

if(WIN32)
    target_link_libraries(main PRIVATE opengl32 gdi32 user32)
else()
    find_package(OpenGL REQUIRED)
    find_package(glfw3 QUIET)
    if(TARGET glfw)
        target_link_libraries(main PRIVATE glfw)
    elseif(TARGET glfw3)
        target_link_libraries(main PRIVATE glfw3)
    else()
        target_link_libraries(main PRIVATE glfw)
    endif()

    if(TARGET OpenGL::GL)
        target_link_libraries(main PRIVATE OpenGL::GL)
    else()
        target_link_libraries(main PRIVATE ${OPENGL_LIBRARIES})
    endif()

    target_link_libraries(main PRIVATE m pthread ${CMAKE_DL_LIBS})
endif()
