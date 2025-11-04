cmake_minimum_required(VERSION 3.10)
project(egl_capture)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(JETSON_MULTIMEDIA_API_INCLUDE_DIR
    "/usr/src/jetson_multimedia_api/include")
set(JETSON_MULTIMEDIA_API_LIB_DIR
    "/usr/lib/aarch64-linux-gnu/tegra")

find_library(Argus_LIB
    NAMES nvargus
    PATHS ${JETSON_MULTIMEDIA_API_LIB_DIR})

add_executable(egl_capture
    main.cpp)

target_include_directories(egl_capture PRIVATE
    ${JETSON_MULTIMEDIA_API_INCLUDE_DIR})

target_link_libraries(egl_capture PRIVATE
    ${Argus_LIB})


