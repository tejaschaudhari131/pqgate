# Feasibility: ML-DSA on QNX 8.0

Researched 20 November 2026. No QNX SDP was available on this
machine, so the QNX side is a documentation and source-level
assessment, not a completed `qcc` build.

## Verdict

**Feasible for the hackathon MVP**, provided we vendor a single
portable ML-DSA-65 implementation instead of porting all of
liboqs. The remaining QNX risk is “compile the already-portable C
with `qcc` and hook `/dev/urandom`,” not “bring up a large crypto
library and its CMake feature probes.”

That compile still has to happen after the SDP is installed. Until
then, the crypto and policy logic are proven on the Linux host
build.

## liboqs

[liboqs](https://github.com/open-quantum-safe/liboqs) is the
obvious full PQC library. It is **not** the right MVP dependency.

- There is **no official liboqs port** in
  [qnx-ports/build-files](https://github.com/qnx-ports/build-files)
  as of this research. The ports dashboard includes OpenSSL 3.5.4
  and 3.6.0, not liboqs or libsodium.
- liboqs CMake is awkward to cross-compile. Issue
  [#2029](https://github.com/open-quantum-safe/liboqs/issues/2029)
  (“liboqs is not ready for cross-compilation”) was closed only
  after people discovered they must set `-DOQS_DIST_BUILD=OFF`
  when the host ISA is not the target ISA. The default is `ON`,
  and with `OQS_OPT_TARGET=auto` the build may pass `-march=native`
  or enable CPU features detected on the **host**.
- `CMAKE_SYSTEM_PROCESSOR` must be a name liboqs recognizes
  (`x86_64`, `aarch64` / `arm64`, …). A typo or a QNX-style
  `aarch64le` can trip `OQS_PERMIT_UNSUPPORTED_ARCHITECTURE`.
- A distribution build wants run-time CPU feature detection
  (getauxval / Windows / Apple APIs). QNX is not one of the
  well-trodden paths.
- Several algorithms and the test harness use **pthreads**. QNX
  has pthreads, but a “build only the library” configuration
  (`-DOQS_BUILD_ONLY_LIB=ON`) is still a large tree.
- **getrandom()** is a Linux syscall. QNX 8.0 does not document
  `getrandom` / `getentropy`. Official guidance is to use the
  [QNX random service](https://qnx.com/developers/docs/8.0/com.qnx.doc.security.system/topic/manual/dev_random.html)
  via `/dev/urandom` (equivalent to `/dev/random` on Neutrino).
  A stock liboqs RNG hook would need to be replaced.

A *possible* later CMake invocation, after SDP is installed:

```bash
source ~/qnx800/qnxsdp-env.sh
cmake -S liboqs -B build-liboqs-qnx \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/pqgate/cmake/qnx.toolchain.cmake \
  -DQNX_ARCH=x86_64 \
  -DOQS_DIST_BUILD=OFF \
  -DOQS_OPT_TARGET=generic \
  -DOQS_BUILD_ONLY_LIB=ON \
  -DOQS_MINIMAL_BUILD="SIG_ml_dsa_65"
```

That remains untried here. Even a successful port is a much
larger binary and a week-sized risk for a mid-December deadline.

## Chosen fallback: PQClean ML-DSA-65 (`clean`)

PQGate vendors a **minimal subset** of
[PQClean](https://github.com/PQClean/PQClean) (commit
`0586a824fc0d49df0b6b6e9179d8d15d06d0974f`):

- `crypto_sign/ml-dsa-65/clean/` — portable C99, no assembly
- `common/fips202.c` / `fips202.h` — SHAKE256
- Our own `src/crypto/randombytes.c` (not PQClean’s Linux-only RNG)

Properties that matter for QNX:

| Topic | Situation |
| --- | --- |
| Threads | None in the sign/verify path |
| Assembly / ISA backends | Not imported (the AVX2 and aarch64 dirs were left out) |
| Endianness | Little-endian loads/stores; both `x86_64` and `aarch64le` are LE |
| libc | C99 + POSIX file/socket I/O; SHAKE contexts `malloc` |
| RNG | Linux: `getrandom`. QNX/other: `/dev/urandom` then `/dev/random` |
| License | CC0 / public domain, compatible with Apache-2.0 project code |
| Size | About 3k lines of C, one algorithm (ML-DSA-65) |

PQClean itself is in maintenance; the Post-Quantum Cryptography
Alliance points new work at `mldsa-native`. That is a reasonable
swap later if we want a faster backend. It is not required for
the demo.

## CMake toolchain for `qcc`

`cmake/qnx.toolchain.cmake` follows the official QNX Everywhere
[porting CMake notes](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.qpg/topic/port_CMake.html)
and CMake’s own QNX toolchain example:

- `CMAKE_SYSTEM_NAME=QNX`
- `qcc` / `q++` with `CMAKE_C_COMPILER_TARGET=gcc_ntox86_64` or
  `gcc_ntoaarch64le`
- `CMAKE_SYSROOT=$QNX_TARGET/<arch>`
- `-D_QNX_SOURCE`, link `-lsocket` (and `-lsecpol` for the gate)

Pitfalls to remember when the SDP lands:

1. Always `source qnxsdp-env.sh` first (`QNX_HOST`, `QNX_TARGET`).
2. Do not pass `-march=native`.
3. Windows hosts need the `.exe` suffix on `qcc` (the toolchain
   file handles this).
4. SDP 8.0 is not supported on macOS or on ARM development hosts.
5. Start the QNX `random` service in the QEMU image if
   `/dev/urandom` is missing.

## What is already proven

The host tests in this repo generate keys, sign a bundle, verify
it, and reject tamper, rollback, and the wrong key. That is the
same `pqgate_bundle_verify` path the QNX resource manager will
call.
