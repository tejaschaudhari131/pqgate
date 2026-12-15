cmake_minimum_required(VERSION 3.16)
project(pqgate C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

option(PQGATE_BUILD_TESTS "Build host verification tests" ON)

# ---- Vendored PQClean ML-DSA-65 (portable C, no asm, no pthreads) ----
set(PQCLEAN_CLEAN ${CMAKE_SOURCE_DIR}/third_party/pqclean/crypto_sign/ml-dsa-65/clean)
set(PQCLEAN_COMMON ${CMAKE_SOURCE_DIR}/third_party/pqclean/common)

add_library(mldsa65 STATIC
  ${PQCLEAN_COMMON}/fips202.c
  ${PQCLEAN_CLEAN}/ntt.c
  ${PQCLEAN_CLEAN}/packing.c
  ${PQCLEAN_CLEAN}/poly.c
  ${PQCLEAN_CLEAN}/polyvec.c
  ${PQCLEAN_CLEAN}/reduce.c
  ${PQCLEAN_CLEAN}/rounding.c
  ${PQCLEAN_CLEAN}/sign.c
  ${PQCLEAN_CLEAN}/symmetric-shake.c
  ${CMAKE_SOURCE_DIR}/src/crypto/randombytes.c
)
target_include_directories(mldsa65 PUBLIC
  ${CMAKE_SOURCE_DIR}/src/crypto
  ${PQCLEAN_CLEAN}
  ${PQCLEAN_COMMON}
)
# Keep third-party warnings from failing the build; our code uses stricter flags.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mldsa65 PRIVATE -O2 -Wall)
endif()

# ---- PQGate core (bundle format, verify, trust, rollback state) ----
add_library(pqgate_core STATIC
  src/bundle.c
  src/trust.c
  src/state.c
)
target_include_directories(pqgate_core PUBLIC
  ${CMAKE_SOURCE_DIR}/include
  ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(pqgate_core PUBLIC mldsa65)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(pqgate_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---- Daemons and tools ----
add_executable(pqgate
  src/pqgate/main.c
  src/pqgate/resmgr.c
)
target_link_libraries(pqgate PRIVATE pqgate_core)
if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  # secpol_resmgr_attach lives in libsecpol; -lsocket is already in the toolchain.
  target_link_libraries(pqgate PRIVATE secpol)
else()
  target_sources(pqgate PRIVATE src/hostproto.c)
endif()
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(pqgate PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(pqsign src/tools/pqsign.c src/hostproto.c)
target_link_libraries(pqsign PRIVATE pqgate_core)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(pqsign PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(mock_ecu src/ecu/mock_ecu.c)
target_link_libraries(mock_ecu PRIVATE pqgate_core)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mock_ecu PRIVATE -Wall -Wextra -Wpedantic)
endif()

# ---- Host tests ----
if(PQGATE_BUILD_TESTS)
  enable_testing()
  add_executable(test_verify tests/test_verify.c)
  target_link_libraries(test_verify PRIVATE pqgate_core)
  if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_verify PRIVATE -Wall -Wextra -Wpedantic -Wno-format-truncation)
  endif()
  add_test(NAME verify_bundle COMMAND test_verify)
  add_test(NAME host_demo
           COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/demo.sh)
  set_tests_properties(host_demo PROPERTIES
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    ENVIRONMENT "PQGATE_BINDIR=${CMAKE_BINARY_DIR};PQGATE_ROOT=${CMAKE_SOURCE_DIR}"
    TIMEOUT 60)
  add_test(NAME cli_check
           COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_cli_check.sh)
  set_tests_properties(cli_check PROPERTIES
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    ENVIRONMENT "PQGATE_BINDIR=${CMAKE_BINARY_DIR};PQGATE_ROOT=${CMAKE_SOURCE_DIR}"
    TIMEOUT 30)
  add_test(NAME qnx_stage
           COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/qnx-stage.sh ${CMAKE_BINARY_DIR}/stage-qnx)
  set_tests_properties(qnx_stage PROPERTIES
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    ENVIRONMENT "PQGATE_BINDIR=${CMAKE_BINARY_DIR};PQGATE_KEYDIR=${CMAKE_BINARY_DIR}/test-keys"
    TIMEOUT 60)
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "QNX")
    add_test(NAME qnx_resmgr_syntax
             COMMAND bash ${CMAKE_SOURCE_DIR}/tests/check_qnx_syntax.sh
                     ${CMAKE_SOURCE_DIR})
  endif()
endif()
