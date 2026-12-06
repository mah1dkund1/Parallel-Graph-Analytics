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

option(PGA_MPI "Build the MPI backend if MPI is available" ON)
option(PGA_TSAN "Build with ThreadSanitizer" OFF)

find_package(OpenMP REQUIRED)

add_library(pga_flags INTERFACE)
target_compile_options(pga_flags INTERFACE -Wall -Wextra -Wpedantic -Wshadow
                       $<$<BOOL:${PGA_WERROR}>:-Werror>)
if(PGA_SANITIZE)
  target_compile_options(pga_flags INTERFACE -fsanitize=address,undefined -fno-sanitize-recover=all
                         -fno-omit-frame-pointer)
  target_link_options(pga_flags INTERFACE -fsanitize=address,undefined)
endif()
if(PGA_TSAN)
  target_compile_options(pga_flags INTERFACE -fsanitize=thread -g)
  target_link_options(pga_flags INTERFACE -fsanitize=thread)
endif()

add_library(pga STATIC src/graph.cpp src/io.cpp src/cache.cpp src/partition.cpp
                       src/generators.cpp src/baselines.cpp src/validate.cpp src/simd.cpp)
target_include_directories(pga PUBLIC include)
option(PGA_METIS "Use METIS for the metis partitioning scheme if it is installed" ON)
if(PGA_METIS)
  find_library(METIS_LIBRARY metis)
  find_path(METIS_INCLUDE_DIR metis.h)
  if(METIS_LIBRARY AND METIS_INCLUDE_DIR)
    message(STATUS "METIS: ${METIS_LIBRARY}")
    target_compile_definitions(pga PUBLIC PGA_HAVE_METIS)
    target_include_directories(pga PRIVATE ${METIS_INCLUDE_DIR})
    target_link_libraries(pga PUBLIC ${METIS_LIBRARY})
  else()
    message(STATUS "METIS: not found, the metis partitioning scheme is disabled")
  endif()
endif()
target_link_libraries(pga PUBLIC OpenMP::OpenMP_CXX PRIVATE pga_flags)

add_executable(pga_run apps/pga_run.cpp)
target_link_libraries(pga_run PRIVATE pga pga_flags)
add_executable(pga_convert apps/pga_convert.cpp)
target_link_libraries(pga_convert PRIVATE pga pga_flags)
add_executable(pga_gen apps/pga_gen.cpp)
target_link_libraries(pga_gen PRIVATE pga pga_flags)

if(PGA_MPI)
  find_package(MPI COMPONENTS CXX)
endif()
if(MPI_CXX_FOUND)
  add_executable(pga_mpi apps/pga_mpi.cpp)
  target_link_libraries(pga_mpi PRIVATE pga pga_flags MPI::MPI_CXX)
else()
  message(STATUS "MPI backend: not built")
endif()

if(PGA_BUILD_TESTS)
  enable_testing()
  find_package(GTest QUIET)
  if(NOT GTest_FOUND)
    include(FetchContent)
    FetchContent_Declare(googletest
      GIT_REPOSITORY https://github.com/google/googletest.git
      GIT_TAG v1.15.2
      GIT_SHALLOW TRUE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
  endif()
  add_executable(pga_tests tests/test_graph.cpp tests/test_algorithms.cpp
                           tests/test_backends.cpp tests/test_partition.cpp)
  target_link_libraries(pga_tests PRIVATE pga pga_flags GTest::gtest_main)
  include(GoogleTest)
  gtest_discover_tests(pga_tests PROPERTIES TIMEOUT 600 DISCOVERY_TIMEOUT 60)

  # Open MPI can crash inside MPI_Init under AddressSanitizer, even in an empty
  # program, so the MPI tests are left out of that build.
  if(MPI_CXX_FOUND AND NOT PGA_SANITIZE)
    add_executable(pga_mpi_tests tests/test_mpi.cpp)
    target_link_libraries(pga_mpi_tests PRIVATE pga pga_flags MPI::MPI_CXX)
    foreach(ranks 1 2 3 4 7)
      add_test(NAME mpi_${ranks}_ranks
               COMMAND ${MPIEXEC_EXECUTABLE} ${MPIEXEC_NUMPROC_FLAG} ${ranks}
                       --oversubscribe --bind-to none $<TARGET_FILE:pga_mpi_tests>)
      # The tests may run more threads than there are cores: waiting threads must sleep.
      set_tests_properties(mpi_${ranks}_ranks PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE
                           ENVIRONMENT "OMP_WAIT_POLICY=passive;HWLOC_COMPONENTS=-gl")
    endforeach()
  endif()
endif()
