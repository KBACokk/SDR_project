cmake_minimum_required(VERSION 3.16)
project(PlutoSDR C)

# По умолчанию Release: фильтрация на 1 МГц должна успевать в реальном времени.
# Для отладки можно явно: cmake -DCMAKE_BUILD_TYPE=Debug ..
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Поиск SoapySDR
find_package(SoapySDR REQUIRED)

set(SOURCE_FILES
    src/main.c
    src/config.c
    src/signal.c
)

add_executable(main ${SOURCE_FILES})

# Математическая библиотека (sin/cos/sqrt в формирующем фильтре)
if(UNIX)
    target_link_libraries(main PRIVATE m)
endif()

# ПодключаЫем папку с хедерами
target_include_directories(main PRIVATE 
    ${PROJECT_SOURCE_DIR}/include
)