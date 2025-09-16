cmake_minimum_required(VERSION 3.15)

project(hvr)
enable_language(ASM)

# C/C++ compilers options
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

message(STATUS "CMAKE_BUILD_TYPE -> ${CMAKE_BUILD_TYPE}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_compile_options(-Wall -Wextra -Werror)

enable_testing()

# Add subdirectories
add_subdirectory(asm)
add_subdirectory(dasm)
add_subdirectory(misc)
add_subdirectory(exe)

