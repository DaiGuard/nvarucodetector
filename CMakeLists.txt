cmake_minimum_required(VERSION 3.10)

# プロジェクト名
project(nvarucodetector)

# C++の標準を設定
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# ライブラリを検索
find_package(PkgConfig REQUIRED)
pkg_check_modules(GST REQUIRED gstreamer-1.0 gstreamer-app-1.0)
find_package(OpenCV REQUIRED) # CMake標準の方法でOpenCVを検索
include_directories()

# 実行可能ファイルの作成
add_executable(nvarucodetector src/main.cpp)

# 実行可能ファイルにライブラリをリンク
target_link_libraries(
    nvarucodetector
    ${GST_LIBRARIES}
    ${OpenCV_LIBS}) # 変数を ${OpenCV_LIBS} に変更

# ソースファイルのディレクトリ
include_directories(
    src/include
    ${GST_INCLUDE_DIRS}
    ${OpenCV_INCLUDE_DIRS} # 変数を ${OpenCV_INCLUDE_DIRS} に変更
)
