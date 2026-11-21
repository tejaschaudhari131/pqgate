# PQGate

A post-quantum signed-update gateway for **QNX 8.0**.

PQGate is a resource manager at `/dev/pqgate` that verifies
**ML-DSA-65** (FIPS 204) signatures on firmware or configuration
bundles, enforces a monotonic rollback counter, and only then hands
the trusted payload to a mock ECU process. Access to the gate is
meant to be confined by a QNX security policy (`secpol`).

This repository is a **local work-in-progress** for the
[QNX Global Hackathon 2026](https://qnx.devpost.com/). It has not
been submitted, and it is not a production security product. The
threat model is a short, honest demo: accept a valid PQ-signed
update, reject tamper / rollback / the wrong key, and show that a
process without the right security type cannot talk to the gate.

## Why QNX, not “crypto on an RTOS”

- **Resource manager.** The gate is a first-class `/dev/pqgate`
  server, not a library call inside the updater.
- **Message passing.** Clients talk to the gate through the QNX
  pathname / channel path (`write` a bundle, close to commit).
- **Security policies.** `secpol_resmgr_attach` plus a policy that
  lets only `updater_t` and `ecu_t` connect; `untrusted_t` is denied.
- **procnto abilities.** The gate is granted `pathspace` so it can
  attach its device; other types are not.

The $3,500 “Best Use of QNX-specific Technologies” bonus is the
reason these facilities are in the MVP, not a later extra.

## Architecture

See [docs/architecture.md](docs/architecture.md) for the data path
and a mermaid diagram. In short:

```
pqsign (host)  -->  signed bundle  -->  pqgate (/dev/pqgate)
                                          |  ML-DSA-65 verify
                                          |  anti-rollback
                                          v
                                       mock_ecu
```

Crypto is a **vendored, portable C99 ML-DSA-65** from PQClean’s
`clean` implementation, not a full liboqs port. See
[docs/feasibility.md](docs/feasibility.md) for why, and for the
QNX cross-compile notes.

## Status (host vs QNX)

| Piece | Status |
| --- | --- |
| ML-DSA-65 sign / verify on Linux | Working (`verify_bundle` test) |
| Bundle format, trust store, anti-rollback | Working on the host |
| `pqsign` host CLI (keygen / sign / verify / submit) | Working |
| `pqgate` POSIX socket daemon + `scripts/demo.sh` | Working on the host |
| QNX resource manager + `secpol` | Source reviewed vs 8.0 docs and syntax-checked with stub headers; needs SDP 8.0 / `qcc` |
| Demo on QEMU | Not run yet (license + SDP required) |

## Host build (Linux, no QNX SDP required)

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

`ctest` runs the unit tests, the end-to-end host storyboard
(`scripts/demo.sh`: daemon + mock ECU + pqsign, including an
unauthorized-client deny as a stand-in for `secpol`), and a
`gcc` syntax check of the QNX resource-manager path.

Or run the storyboard directly:

```bash
./scripts/demo.sh
```

Manual walk-through with the CLI:

```bash
mkdir -p /tmp/pqg/trust /tmp/pqg/state
./build/pqsign keygen --pk /tmp/pqg/trust/root.pk --sk /tmp/pqg/root.sk
echo 'ecu-firmware-v1' > /tmp/pqg/fw.bin
./build/pqsign sign --pk /tmp/pqg/trust/root.pk --sk /tmp/pqg/root.sk \
    --counter 1 --in /tmp/pqg/fw.bin --out /tmp/pqg/update.pqg
./build/pqgate --trust /tmp/pqg/trust --state /tmp/pqg/state \
    --applied /tmp/pqg/applied.bin --check /tmp/pqg/update.pqg
# A second --check of the same bundle is rejected (rollback).
```

## QNX 8.0 build (after the SDP is installed)

1. Get the free non-commercial license and install SDP 8.0.
   Exact steps: [docs/setup-qnx.md](docs/setup-qnx.md).
2. Create a QEMU target from the official QSTI.
3. Cross-compile:

```bash
source ~/qnx800/qnxsdp-env.sh          # placeholder: your SDP path
cmake -S . -B build-qnx \
  -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake \
  -DQNX_ARCH=x86_64                    # or aarch64le for a Pi
cmake --build build-qnx
```

4. Deploy `pqgate`, `mock_ecu`, the trust-store public key, and
   [policy/pqgate.policy](policy/pqgate.policy) as described in
   [qemu/README.md](qemu/README.md).

`QNX_ARCH`, the SDP path, and the QEMU image location are
placeholders until the license is on the machine.

## Demo

On the host, `scripts/demo.sh` is the full storyboard (valid
accept; tampered / rollback / wrong-key / unsigned reject;
unauthorized client denied; ECU loop still running).

The intended sub-3-minute **QNX** video is storyboarded in
[docs/demo-script.md](docs/demo-script.md). It has not been
recorded on QEMU yet.

## Further docs

- [docs/architecture.md](docs/architecture.md) — data path and mermaid diagram
- [docs/feasibility.md](docs/feasibility.md) — liboqs vs vendored ML-DSA-65
- [docs/setup-qnx.md](docs/setup-qnx.md) — license, SDP 8.0, QEMU
- [docs/qnx-compile-notes.md](docs/qnx-compile-notes.md) — remaining `qcc` risks
- [SECURITY.md](SECURITY.md) — STRIDE threat model and out-of-scope list
- [CONTRIBUTING.md](CONTRIBUTING.md) — host/QNX build notes
- [docs/devpost-writeup.md](docs/devpost-writeup.md) — draft Devpost text
- [docs/codelab-draft.md](docs/codelab-draft.md) — draft Best Codelab outline

## License

PQGate is licensed under the [Apache License 2.0](LICENSE).

The vendored ML-DSA-65 and SHAKE code under `third_party/pqclean/`
is CC0 / public domain; see [NOTICE](NOTICE) and
`third_party/pqclean/ORIGIN`.

## QNX Development License note

The QNX Development License (QDL) non-commercial terms include a
restriction on publishing performance comparisons of QNX (QDL
§4.6(i)). This project does **not** include OS performance
benchmarks, Linux-vs-QNX timing tables, or latency bake-offs.

## What this is not

PQGate is a hackathon MVP. It is not a production secure-boot or
OTA design: the trust store is a directory of raw public keys, the
rollback counter is a file, there is no formal verification, and
we do not claim side-channel or fault-injection resistance for the
portable C implementation.
