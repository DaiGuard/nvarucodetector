cmake_minimum_required(VERSION 3.10)

# プロジェクト名
project(rtc_pub)

# C++の標準を設定
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# ライブラリを検索
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED
    gstreamer-1.0
    gstreamer-base-1.0
    gstreamer-video-1.0
    gstreamer-app-1.0)
find_package(OpenCV REQUIRED) # CMake標準の方法でOpenCVを検索
find_package(CUDA REQUIRED)

# Jetson Multimedia API のインクルードパス
set(JETSON_MULTIMEDIA_API_INCLUDE_DIR "/usr/src/jetson_multimedia_api/include")


# 実行可能ファイルの作成
add_executable(rtc_pub
    src/rtc_pub/main.cpp)

# 共有ライブラリとしてプラグインを作成
add_library(testfilter MODULE 
    src/testfilter/testfilter.cpp
    src/testfilter/testfilter.h)

add_library(nvtestfilter MODULE 
    src/nvtestfilter/nvtestfilter.cpp
    src/nvtestfilter/nvtestfilter.h)


target_include_directories(
    rtc_pub
    PRIVATE
    ${GST_INCLUDE_DIRS}
    ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(
    rtc_pub
    PRIVATE
    ${GST_LIBRARIES}
    ${OpenCV_LIBS}
)

target_include_directories(
    testfilter
    PRIVATE
    ${GST_INCLUDE_DIRS}
)

target_link_libraries(
    testfilter
    PRIVATE
    ${GST_LIBRARIES}
)

target_include_directories(
    nvtestfilter
    PRIVATE
    ${GST_INCLUDE_DIRS}
    ${OpenCV_INCLUDE_DIRS}
    ${CUDA_INCLUDE_DIRS}
    ${JETSON_MULTIMEDIA_API_INCLUDE_DIR}
)

target_link_libraries(
    nvtestfilter
    PRIVATE
    ${GST_LIBRARIES}
    ${OpenCV_LIBS}
    ${CUDA_LIBRARIES}
)
