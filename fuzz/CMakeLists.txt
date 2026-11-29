# SPDX-License-Identifier: MIT
#
# Receive-path fuzz harnesses for the portable cores (docs/FUZZING.md).
#
# A separate project, so that the library build and its gates are unchanged.
# Configure it with Clang, which supplies libFuzzer:
#   cmake -S fuzz -B "$FUZZ_WORK/build" -DCMAKE_C_COMPILER=clang
#   cmake --build "$FUZZ_WORK/build"
# Outputs: fuzz_adp, fuzz_acmp, fuzz_acmp_adp and fuzz_maap, one libFuzzer
# binary per receive path, and make_seeds, which writes their seed corpora.
cmake_minimum_required(VERSION 3.20)
project(tsn_c_stack_fuzz LANGUAGES C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
if(NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "The harnesses need Clang's libFuzzer: configure with -DCMAKE_C_COMPILER=clang")
endif()
set(CORE "${CMAKE_CURRENT_SOURCE_DIR}/..")
# Every sanitizer finding stops the run, so libFuzzer keeps its reproducer.
set(SANITIZERS -fsanitize=address,undefined -fno-sanitize-recover=all)
add_compile_options(-Wall -Wextra -Werror -g -O1 -fno-omit-frame-pointer ${SANITIZERS})
add_link_options(${SANITIZERS})

# The cores as shipped, with their debug assertions enabled (no NDEBUG).
add_library(fuzz_cores STATIC "${CORE}/src/adp.c" "${CORE}/src/acmp.c" "${CORE}/src/maap.c")
target_include_directories(fuzz_cores PUBLIC "${CORE}/include")
target_compile_options(fuzz_cores PRIVATE -fsanitize=fuzzer-no-link)

function(fuzz_harness name)
  add_executable(${name} ${ARGN})
  target_link_libraries(${name} PRIVATE fuzz_cores)
  target_compile_options(${name} PRIVATE -fsanitize=fuzzer)
  target_link_options(${name} PRIVATE -fsanitize=fuzzer)
endfunction()

fuzz_harness(fuzz_adp fuzz_adp.c)
fuzz_harness(fuzz_acmp fuzz_acmp.c acmp_fake.c)
fuzz_harness(fuzz_acmp_adp fuzz_acmp_adp.c acmp_fake.c acmp_frame.c)
fuzz_harness(fuzz_maap fuzz_maap.c)

add_executable(make_seeds make_seeds.c acmp_frame.c)
target_link_libraries(make_seeds PRIVATE fuzz_cores)
