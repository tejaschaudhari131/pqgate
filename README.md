# PQGate

**Post-quantum signed updates for QNX 8.0.**
A resource manager at `/dev/pqgate` that verifies **ML-DSA-65**
(FIPS 204) signatures on firmware / configuration bundles, enforces a
monotonic anti-rollback counter, and only then hands the payload to a
(mock) ECU process. Access to the gate is confined by a QNX security
policy (`secpol`). A host tool, `pqsign` + `scripts/qnx-stage.sh`,
signs updates and stages a ready-to-deploy tree for a QNX 8.0 target.

Entry for the [QNX Global Hackathon 2026](https://qnx.devpost.com/).
Hackathon MVP, not a production security product.

| | |
| --- | --- |
| QNX version | QNX SDP 8.0 (QNX Everywhere, non-commercial) |
| Target | x86_64 QSTI for QEMU (`aarch64le` / Raspberry Pi also configured) |
| Toolchain | `qcc` (`gcc_ntox86_64` / `gcc_ntoaarch64le`) via [`cmake/qnx.toolchain.cmake`](cmake/qnx.toolchain.cmake) |
| Host build | Linux, GCC or Clang, CMake ≥ 3.16, Python 3 (demo scripts only) |
| License | Apache-2.0 (project), CC0 (vendored PQClean subset) |

## Status — read this first

| Piece | Status |
| --- | --- |
| ML-DSA-65 sign / verify, bundle format, trust store, anti-rollback | **Working** on Linux (35 unit checks) |
| `pqsign` host CLI (keygen / sign / verify / submit) | **Working** on Linux |
| `scripts/qnx-stage.sh` — signs bundles and stages a QNX deployment tree | **Working** on Linux |
| `pqgate` POSIX socket daemon + `scripts/demo.sh` storyboard | **Working** on Linux |
| QNX resource manager + `secpol` path (`src/pqgate/resmgr.c`, `#ifdef __QNX__`) | Written against the SDP 8.0 docs and syntax-checked with stub headers. **Not yet compiled with `qcc` or run on QNX** — see [docs/qnx-compile-notes.md](docs/qnx-compile-notes.md) |
| Demo on QEMU | **Not yet run** (needs the QNX license + SDP on a developer machine) |

Nothing in this repository claims PQGate has run on a QNX target
until that row is updated with a real session.

## Quick start (Linux host, no QNX SDP needed)

```bash
git clone https://github.com/tejaschaudhari131/pqgate.git
cd pqgate
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure   # 5 tests
./scripts/demo.sh                             # end-to-end storyboard
./scripts/qnx-stage.sh                        # sign + stage for a QNX target -> ./stage-qnx
```

`ctest` runs: the ML-DSA-65 / bundle unit tests (`verify_bundle`), the
host storyboard (`host_demo`), a `pqgate --check` regression
(`cli_check`), the QNX staging tool (`qnx_stage`), and a `gcc
-fsyntax-only` check of the QNX resource-manager path against stub
headers (`qnx_resmgr_syntax`; the stubs are not the QNX SDK).

`scripts/demo.sh` starts the gate daemon and the mock ECU, then:
accepts a valid update; rejects a tampered payload, a replayed
(rollback) bundle, a bundle from an untrusted key, and a truncated
unsigned file; denies a client without the auth token (host stand-in
for the `secpol` deny); and checks that the ECU loop is still running.

Manual walk-through:

```bash
mkdir -p /tmp/pqg/trust /tmp/pqg/state
./build/pqsign keygen --pk /tmp/pqg/trust/root.pk --sk /tmp/pqg/root.sk
echo 'ecu-firmware-v1' > /tmp/pqg/fw.bin
./build/pqsign sign --pk /tmp/pqg/trust/root.pk --sk /tmp/pqg/root.sk \
    --counter 1 --in /tmp/pqg/fw.bin --out /tmp/pqg/update.pqg
./build/pqgate --trust /tmp/pqg/trust --state /tmp/pqg/state \
    --applied /tmp/pqg/applied.bin --check /tmp/pqg/update.pqg   # accepted
./build/pqgate --trust /tmp/pqg/trust --state /tmp/pqg/state \
    --applied /tmp/pqg/applied.bin --check /tmp/pqg/update.pqg   # rollback rejected
```

## Architecture

```
 Development host (Linux)                 QNX 8.0 target (QEMU / Pi)
 ------------------------                 --------------------------------------
 pqsign keygen/sign  --->  .pqg bundle --> updater_t:  cat update.pqg > /dev/pqgate
 qnx-stage.sh  ---> stage-qnx/ (pk,           |  _IO_WRITE messages (native message passing)
                    policy, startup,          v
                    bundles, buildfile)    pqgate_t: resource manager /dev/pqgate
                                              |  ML-DSA-65 verify (trust store *.pk)
                                              |  anti-rollback counter per key
                                              v  publish payload
                                           ecu_t: mock_ecu control loop (never verifies)
                                           untrusted_t: connect denied by secpol
```

Details, the bundle format, and a mermaid diagram:
[docs/architecture.md](docs/architecture.md). Threat model:
[SECURITY.md](SECURITY.md).

The same `pqgate_accept_bundle()` path is used by `pqgate --check`,
the Linux socket daemon, and the QNX resource manager's
`io_close_ocb` handler, so the host tests exercise the verify logic
the QNX build will run.

Crypto is a **vendored, portable C99 ML-DSA-65** from PQClean's
`clean` implementation (no assembly, no threads), plus SHAKE256 and
our own `randombytes` (`getrandom` on Linux, `/dev/urandom` on QNX).
Why not liboqs: [docs/feasibility.md](docs/feasibility.md).

## How PQGate uses QNX (where to look)

| QNX facility | Files / functions |
| --- | --- |
| Resource manager at `/dev/pqgate` | `src/pqgate/resmgr.c`: `dispatch_create_channel`, `iofunc_attr_init`, extended OCB (`IOFUNC_OCB_T`), chunked `io_write`, verify-and-commit in `io_close_ocb` |
| Security policies | `secpol_resmgr_attach()` in `resmgr.c`; types / `allow_attach` / `channel connect` / `mount_point` rules in [`policy/pqgate.policy`](policy/pqgate.policy); `on -T <type>` launch in [`qemu/startup.sh.fragment`](qemu/startup.sh.fragment) |
| procnto abilities | `procmgr_ability()` request for `PROCMGR_AID_PATHSPACE` / `PROCMGR_AID_PUBLIC_CHANNEL` in `resmgr.c`; `pathspace` ability rule in the policy |
| Native message passing | Clients `write()` a bundle to `/dev/pqgate` (`_IO_WRITE` to the gate's channel); the gate and the updater never share an address space |
| Boot / image customization | [`qemu/buildfile.fragment`](qemu/buildfile.fragment) (`mkifs`), generated `stage-qnx/pqgate.build` |
| Toolchain | [`cmake/qnx.toolchain.cmake`](cmake/qnx.toolchain.cmake): `CMAKE_SYSTEM_NAME=QNX`, `qcc`, `-D_QNX_SOURCE`, `-lsocket -lsecpol` |
| RNG | `src/crypto/randombytes.c`: QNX `random` service via `/dev/urandom` |

## QNX 8.0 build and run (needs the SDP)

1. Get the free non-commercial license and install SDP 8.0 + the QSTI
   for QEMU: [docs/setup-qnx.md](docs/setup-qnx.md).
2. Cross-compile:

   ```bash
   source ~/qnx800/qnxsdp-env.sh            # your SDP install path
   cmake -S . -B build-qnx \
     -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake -DQNX_ARCH=x86_64
   cmake --build build-qnx
   ```

3. Stage (on the host; picks up `build-qnx/` binaries automatically):

   ```bash
   cmake -S . -B build && cmake --build build   # host pqsign
   ./scripts/qnx-stage.sh                         # -> stage-qnx/ + MANIFEST.txt
   ```

4. Compile the policy with `secpolcompile` (SDP host tool), copy
   `stage-qnx/` onto the QSTI (or merge `stage-qnx/pqgate.build` into
   the image buildfile), then on the target:

   ```sh
   secpolpush
   sh /etc/pqgate/startup.sh
   on -T updater_t   /bin/sh -c 'cat /tmp/updates/good.pqg > /dev/pqgate'      # accepted
   on -T updater_t   /bin/sh -c 'cat /tmp/updates/tampered.pqg > /dev/pqgate'  # rejected
   on -T untrusted_t /bin/sh -c 'cat /tmp/updates/good-v2.pqg > /dev/pqgate'   # denied by policy
   ```

Known first-`qcc`-build risks are listed in
[docs/qnx-compile-notes.md](docs/qnx-compile-notes.md); QEMU deploy
notes are in [qemu/README.md](qemu/README.md).

## Keys and secrets

No keys are committed. `keys/`, `stage-qnx/`, `*.sk`, `*.pk` and
`*.pqg` are gitignored; every script generates fresh demo keys. Only
the **public** key is staged for the target.

## Further docs

- [docs/architecture.md](docs/architecture.md) — components, bundle format, data path
- [docs/feasibility.md](docs/feasibility.md) — liboqs vs vendored ML-DSA-65
- [docs/setup-qnx.md](docs/setup-qnx.md) — license, SDP 8.0, QEMU
- [docs/fast-path-qnx.md](docs/fast-path-qnx.md) — copy-paste runbook: SDP 8.0 install, QSTI on QEMU, qcc build, run, record
- [docs/qnx-compile-notes.md](docs/qnx-compile-notes.md) — remaining `qcc` risks
- [SECURITY.md](SECURITY.md) — STRIDE threat model and out-of-scope list
- [docs/devpost-writeup.md](docs/devpost-writeup.md) — submission text
- [docs/demo-script.md](docs/demo-script.md) — demo video script
- [docs/codelab-draft.md](docs/codelab-draft.md) — codelab draft
- [docs/linux-run-output.txt](docs/linux-run-output.txt) — captured output of a fresh-clone build, tests, demo and staging run (14 Dec 2026)

## License

Apache License 2.0 — see [LICENSE](LICENSE). The vendored ML-DSA-65 and
SHAKE code under `third_party/pqclean/` is CC0 / public domain; see
[NOTICE](NOTICE) and `third_party/pqclean/ORIGIN`.

The QNX Development License (non-commercial) restricts publishing
performance comparisons of QNX (QDL §4.6(i)). This project publishes
no OS benchmarks or Linux-vs-QNX timing.

## What this is not

Not a production secure-boot or OTA design: the trust store is a
directory of raw public keys, the rollback counter is a file, there is
no formal verification, and no side-channel or fault-injection
resistance is claimed for the portable C implementation.
