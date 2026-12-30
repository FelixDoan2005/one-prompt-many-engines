cmake_minimum_required(VERSION 3.16)
project(Tidewater CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ENGINE_ARCH: value for -march. Empty = compiler default (portable x86-64).
# The competition build uses x86-64-v2 (SSE4.2 + POPCNT); startup verifies CPU support.
set(ENGINE_ARCH "x86-64-v2" CACHE STRING "Target -march value (empty for compiler default)")
option(ENGINE_SANITIZE "Build with ASan/UBSan (Linux/clang; not for release)" OFF)
option(ENGINE_LTO "Enable link-time optimisation" ON)
set(ENGINE_NNUE_HIDDEN "512" CACHE STRING "NNUE hidden layer width (must match the embedded/loaded network)")
set(ENGINE_NNUE_KB "1" CACHE STRING "NNUE king input buckets: 1 or 4 (must match the network)")
# Optional GCC profile-guided optimisation, two passes in the SAME build directory:
#   configure with -DENGINE_PGO=GENERATE, build, run `tidewater bench 13`,
#   re-configure with -DENGINE_PGO=USE, build again. Search behaviour is unchanged.
set(ENGINE_PGO "" CACHE STRING "Profile-guided optimisation pass: empty, GENERATE or USE")
set(ENGINE_PGO_DIR "${CMAKE_BINARY_DIR}/pgo-profile" CACHE PATH "Directory holding the PGO profile data")

set(ENGINE_SOURCES
  src/bitboard.cpp
  src/position.cpp
  src/movegen.cpp
  src/eval.cpp
  src/nnue.cpp
  src/net_embedded.cpp
  src/tt.cpp
  src/search.cpp
  src/uci.cpp
  src/tests.cpp
  src/datagen.cpp
  src/main.cpp
)

add_executable(tidewater ${ENGINE_SOURCES})
target_include_directories(tidewater PRIVATE src)
target_compile_definitions(tidewater PRIVATE TW_NNUE_HIDDEN=${ENGINE_NNUE_HIDDEN} TW_NNUE_KB=${ENGINE_NNUE_KB})

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(tidewater PRIVATE -Wall -Wextra -Wno-unused-parameter)
  if(CMAKE_BUILD_TYPE STREQUAL "Release")
    target_compile_options(tidewater PRIVATE -O3 -fno-plt)
  endif()
  if(ENGINE_ARCH)
    target_compile_options(tidewater PRIVATE -march=${ENGINE_ARCH})
    target_compile_definitions(tidewater PRIVATE ENGINE_ARCH_NAME="${ENGINE_ARCH}")
  endif()
  if(ENGINE_SANITIZE)
    target_compile_options(tidewater PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer -g)
    target_link_options(tidewater PRIVATE -fsanitize=address,undefined)
  endif()
  if(ENGINE_PGO STREQUAL "GENERATE")
    target_compile_options(tidewater PRIVATE -fprofile-generate=${ENGINE_PGO_DIR} -fprofile-update=single)
    target_link_options(tidewater PRIVATE -fprofile-generate=${ENGINE_PGO_DIR})
  elseif(ENGINE_PGO STREQUAL "USE")
    target_compile_options(tidewater PRIVATE -fprofile-use=${ENGINE_PGO_DIR} -fprofile-correction -Wno-missing-profile)
    target_link_options(tidewater PRIVATE -fprofile-use=${ENGINE_PGO_DIR} -fprofile-correction)
  elseif(ENGINE_PGO)
    message(FATAL_ERROR "ENGINE_PGO must be empty, GENERATE or USE")
  endif()
  if(MINGW)
    # Self-contained executable: no MSYS2 runtime DLLs needed at run time
    target_link_options(tidewater PRIVATE -static -static-libgcc -static-libstdc++ -Wl,--stack,16777216)
  endif()
endif()

if(ENGINE_LTO AND CMAKE_BUILD_TYPE STREQUAL "Release" AND NOT ENGINE_SANITIZE)
  include(CheckIPOSupported)
  check_ipo_supported(RESULT ipo_ok OUTPUT ipo_msg LANGUAGES CXX)
  if(ipo_ok)
    set_property(TARGET tidewater PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
  endif()
endif()

find_package(Threads REQUIRED)
target_link_libraries(tidewater PRIVATE Threads::Threads)
