cmake_minimum_required(VERSION 3.20)
project(quillon VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# "portable" targets baseline x86-64; "x86-64-v3" needs AVX2/BMI2/POPCNT and is
# checked at startup.
set(QUILLON_ARCH "x86-64-v3" CACHE STRING "portable | x86-64-v3 | native")
set(QUILLON_NET "${CMAKE_CURRENT_SOURCE_DIR}/nets/quillon.nnue" CACHE FILEPATH "Network to embed")
set(QUILLON_HL "512" CACHE STRING "Hidden layer size of the network")
option(QUILLON_LTO "Link time optimisation" ON)
set(QUILLON_PGO "off" CACHE STRING "off | generate | use")
set(QUILLON_PGO_DIR "${CMAKE_CURRENT_BINARY_DIR}/pgo" CACHE PATH "Profile directory")
option(QUILLON_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
option(QUILLON_TUNE "Expose search constants as UCI options" OFF)

set(ENGINE_SOURCES
    src/bitboard.cpp
    src/position.cpp
    src/movegen.cpp
    src/eval.cpp
    src/nnue.cpp
    src/tt.cpp
    src/movepick.cpp
    src/search.cpp
    src/bench.cpp
    src/datagen.cpp
    src/uci.cpp)
if(QUILLON_TUNE)
    list(APPEND ENGINE_SOURCES src/arena.cpp)
endif()

add_executable(quillon src/main.cpp src/netdata.cpp ${ENGINE_SOURCES})
add_executable(quillon_tests tests/tests.cpp ${ENGINE_SOURCES} src/netdata.cpp)

find_package(Threads REQUIRED)

foreach(target quillon quillon_tests)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(${target} PRIVATE Threads::Threads)
    target_compile_definitions(${target} PRIVATE NNUE_HL=${QUILLON_HL} QUILLON_VERSION="${PROJECT_VERSION}")
    if(QUILLON_TUNE)
        target_compile_definitions(${target} PRIVATE QUILLON_TUNE)
    endif()
    if(EXISTS "${QUILLON_NET}")
        target_compile_definitions(${target} PRIVATE QUILLON_EMBED_NET QUILLON_NET_PATH="${QUILLON_NET}")
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter)
        if(QUILLON_ARCH STREQUAL "native")
            target_compile_options(${target} PRIVATE -march=native)
        elseif(QUILLON_ARCH STREQUAL "x86-64-v3")
            target_compile_options(${target} PRIVATE -march=x86-64-v3)
        endif()
        if(QUILLON_SANITIZE)
            target_compile_options(${target} PRIVATE -g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all)
            target_link_options(${target} PRIVATE -fsanitize=address,undefined)
        else()
            target_compile_options(${target} PRIVATE -O3)
        endif()
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND NOT QUILLON_PGO STREQUAL "off")
            # keep profile file names short: full build paths can exceed the Windows path limit
            file(TO_NATIVE_PATH "${CMAKE_CURRENT_BINARY_DIR}" native_binary_dir)
            target_compile_options(${target} PRIVATE "-fprofile-prefix-path=${native_binary_dir}")
        endif()
        if(QUILLON_PGO STREQUAL "generate")
            target_compile_options(${target} PRIVATE -fprofile-generate=${QUILLON_PGO_DIR})
            target_link_options(${target} PRIVATE -fprofile-generate=${QUILLON_PGO_DIR})
        elseif(QUILLON_PGO STREQUAL "use")
            target_compile_options(${target} PRIVATE -fprofile-use=${QUILLON_PGO_DIR} -fprofile-partial-training -Wno-missing-profile)
            target_link_options(${target} PRIVATE -fprofile-use=${QUILLON_PGO_DIR})
        endif()
        if(WIN32 AND NOT QUILLON_SANITIZE)
            target_link_options(${target} PRIVATE -static)
        endif()
    endif()
endforeach()

if(QUILLON_LTO AND NOT QUILLON_SANITIZE)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT ipo_ok)
    if(ipo_ok)
        set_target_properties(quillon PROPERTIES INTERPROCEDURAL_OPTIMIZATION ON)
    endif()
endif()
# the embedded network is plain data in top level assembly: keep it out of LTO
set_source_files_properties(src/netdata.cpp PROPERTIES COMPILE_OPTIONS "-fno-lto")
if(EXISTS "${QUILLON_NET}")
    set_property(SOURCE src/netdata.cpp APPEND PROPERTY OBJECT_DEPENDS "${QUILLON_NET}")
endif()

enable_testing()
add_test(NAME unit COMMAND quillon_tests)
