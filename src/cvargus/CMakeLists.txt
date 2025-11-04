cmake_minimum_required(VERSION 3.10)
project(cvargus)

set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(CUDA REQUIRED)
find_package(OpenCV REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED 
    gstreamer-1.0
    gstreamer-app-1.0
    gstreamer-video-1.0)

set(JETSON_MULTIMEDIA_API_INCLUDE_DIR
    "/usr/src/jetson_multimedia_api/include")
set(JETSON_MULTIMEDIA_API_LIB_DIR
    "/usr/lib/aarch64-linux-gnu/tegra")
find_library(NVBUFSURFACE_LIB
    NAMES nvbufsurface
    PATHS ${JETSON_MULTIMEDIA_API_LIB_DIR})

add_executable(cvargus
    main.cpp)

target_include_directories(cvargus PRIVATE
    ${GST_INCLUDE_DIRS}
    ${JETSON_MULTIMEDIA_API_INCLUDE_DIR}
    ${OpenCV_INCLUDE_DIRS})

target_compile_options(cvargus PRIVATE
    ${GST_CFLAGS_OTHER})

target_link_libraries(cvargus PRIVATE
    ${GST_LIBRARIES}
    ${NVBUFSURFACE_LIB}
    ${OpenCV_LIBS})
