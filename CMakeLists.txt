cmake_minimum_required(VERSION 3.10)

# プロジェクト名
project(nvarucodetector)

# 出力先
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# サブディレクトリを追加
add_subdirectory(src/cvargus)
add_subdirectory(src/egl_capture)