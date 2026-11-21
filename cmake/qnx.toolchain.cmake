# QNX SDP 8.0 CMake toolchain for PQGate.
#
# Prerequisites:
#   source ~/qnx800/qnxsdp-env.sh   # sets QNX_HOST and QNX_TARGET
#
# Configure (x86_64 QEMU target, the usual first target):
#   cmake -S . -B build-qnx \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake \
#     -DQNX_ARCH=x86_64
#
# Configure (Raspberry Pi / aarch64le):
#   cmake -S . -B build-qnx-aarch64 \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake \
#     -DQNX_ARCH=aarch64le
#
# This file is unused for the Linux host build. Do not pass it when
# compiling tests on the development machine.

if(NOT DEFINED ENV{QNX_HOST} OR NOT DEFINED ENV{QNX_TARGET})
  message(FATAL_ERROR
    "QNX_HOST and QNX_TARGET are not set. Source qnxsdp-env.sh from your "
    "SDP 8.0 install (typically ~/qnx800/qnxsdp-env.sh) and retry.")
endif()

if(NOT DEFINED QNX_ARCH OR QNX_ARCH STREQUAL "")
  set(QNX_ARCH "x86_64" CACHE STRING "QNX target architecture: x86_64 or aarch64le")
endif()

if(QNX_ARCH STREQUAL "x86_64")
  set(_qnx_processor "x86_64")
  set(_qnx_sysroot_subdir "x86_64")
  set(_qnx_compiler_target "gcc_ntox86_64")
elseif(QNX_ARCH STREQUAL "aarch64le")
  set(_qnx_processor "aarch64")
  set(_qnx_sysroot_subdir "aarch64le")
  set(_qnx_compiler_target "gcc_ntoaarch64le")
else()
  message(FATAL_ERROR "Unsupported QNX_ARCH='${QNX_ARCH}' (use x86_64 or aarch64le)")
endif()

set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_VERSION 8.0.0)
set(CMAKE_SYSTEM_PROCESSOR "${_qnx_processor}")

set(QNX_HOST "$ENV{QNX_HOST}")
set(QNX_TARGET "$ENV{QNX_TARGET}")

set(_qnx_exe "")
if(CMAKE_HOST_WIN32)
  set(_qnx_exe ".exe")
endif()

# qcc/q++ are the SDP front ends (they wrap GCC). qnxsdp-env.sh puts them
# on PATH; we still pin the absolute path so CMake is reproducible.
set(CMAKE_C_COMPILER   "${QNX_HOST}/usr/bin/qcc${_qnx_exe}")
set(CMAKE_CXX_COMPILER "${QNX_HOST}/usr/bin/q++${_qnx_exe}")
set(CMAKE_ASM_COMPILER "${QNX_HOST}/usr/bin/qcc${_qnx_exe}")
set(CMAKE_AR           "${QNX_HOST}/usr/bin/nto${_qnx_processor}-ar${_qnx_exe}")
set(CMAKE_RANLIB       "${QNX_HOST}/usr/bin/nto${_qnx_processor}-ranlib${_qnx_exe}")

set(CMAKE_C_COMPILER_TARGET   "${_qnx_compiler_target}")
set(CMAKE_CXX_COMPILER_TARGET "${_qnx_compiler_target}")
set(CMAKE_ASM_COMPILER_TARGET "${_qnx_compiler_target}")

# SDP target headers/libs live under target/qnx/<arch>.
set(CMAKE_SYSROOT "${QNX_TARGET}/${_qnx_sysroot_subdir}")
set(CMAKE_FIND_ROOT_PATH "${QNX_TARGET}/${_qnx_sysroot_subdir}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# _QNX_SOURCE exposes QNX extensions used by the resource-manager headers.
set(CMAKE_C_FLAGS_INIT   "-D_QNX_SOURCE")
set(CMAKE_CXX_FLAGS_INIT "-D_QNX_SOURCE")
set(CMAKE_EXE_LINKER_FLAGS_INIT    "-lsocket")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-lsocket")

# Do not enable host-native ISA flags when cross-compiling. PQGate's
# vendored ML-DSA is portable C; leave CPU tuning to a later, optional
# backend. Do not add timing or comparison flags here (QDL 4.6(i)).
