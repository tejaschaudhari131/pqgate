# Contributing (lite)

PQGate is a short-deadline hackathon project. This file is the
build and test section you need to work on it locally. Please do
not add OS performance benchmarks or Linux-vs-QNX timing (QDL
§4.6(i)).

## Host build (no QNX SDP)

A Linux x86_64 host with CMake 3.16+, a C99 compiler, and Python 3
(for the demo’s tamper step) is enough:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

That runs:

- `verify_bundle` — ML-DSA-65 sign/verify, tamper, rollback, wrong key
- `host_demo` — `scripts/demo.sh` (daemon + mock ECU + pqsign)
- `qnx_resmgr_syntax` — `gcc -fsyntax-only` of the QNX path against
  `tests/qnx_stubs/` (not a `qcc` build)

Manual demo:

```bash
./scripts/demo.sh
```

By default it looks for binaries in `./build`. Override with
`PQGATE_BINDIR` and `PQGATE_ROOT` if needed.

## QNX 8.0 cross-build (after the SDP is installed)

See [docs/setup-qnx.md](docs/setup-qnx.md) for the license and QSC
steps, and [docs/qnx-compile-notes.md](docs/qnx-compile-notes.md)
for known risks. Then:

```bash
source ~/qnx800/qnxsdp-env.sh
cmake -S . -B build-qnx \
  -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake \
  -DQNX_ARCH=x86_64
cmake --build build-qnx
```

Do not claim a successful on-target run until this has been done.

## Style and scope

- C99, compile our code with `-Wall -Wextra`.
- Keep the crypto vendored and portable; do not add a liboqs
  dependency to the MVP without a time-boxed, successful `qcc`
  port.
- The official Submission must stay un-clicked until the project
  owner reviews the rules and approves it.
