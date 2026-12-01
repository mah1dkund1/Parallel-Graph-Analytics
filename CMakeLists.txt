cmake_minimum_required(VERSION 3.22)
project(parallel_graph_analytics VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(PGA_BUILD_TESTS "Build the unit tests" ON)
option(PGA_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
option(PGA_WERROR "Treat warnings as errors" OFF)

add_library(pga_flags INTERFACE)
target_compile_options(pga_flags INTERFACE -Wall -Wextra -Wpedantic -Wshadow
                       $<$<BOOL:${PGA_WERROR}>:-Werror>)
if(PGA_SANITIZE)
  target_compile_options(pga_flags INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=all
                         -fno-omit-frame-pointer)
  target_link_options(pga_flags INTERFACE -fsanitize=address,undefined)
endif()

