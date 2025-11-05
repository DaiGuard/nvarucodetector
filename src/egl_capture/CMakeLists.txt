cmake_minimum_required(VERSION 3.10)
project(egl_capture)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(JETSON_MULTIMEDIA_API_INCLUDE_DIR
    "/usr/src/jetson_multimedia_api/include")
set(JETSON_MULTIMEDIA_API_LIB_DIR
    "/usr/lib/aarch64-linux-gnu/tegra")

# find_package(CUDAToolkit REQUIRED)
find_package(OpenCV REQUIRED)

# find_library(Argus_LIB
#     NAMES nvargus
#     PATHS ${JETSON_MULTIMEDIA_API_LIB_DIR})

add_executable(egl_capture
    main.cpp)

target_include_directories(egl_capture PRIVATE
    ${JETSON_MULTIMEDIA_API_INCLUDE_DIR}
    ${CUDA_INCLUDE_DIRS}    
    ${OpenCV_INCLUDE_DIRS})

target_link_directories(egl_capture PRIVATE
    ${JETSON_MULTIMEDIA_API_LIB_DIR}
    "/usr/local/cuda-12.6/targets/aarch64-linux/lib")

target_link_libraries(egl_capture PRIVATE
    nvargus
    ${OpenCV_LIBS}
    cuda
    EGL
    nppisu
    nppig
    nppicc)


