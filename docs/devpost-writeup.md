# Devpost write-up (draft)

Fill this into the Devpost project form before Submit. Claims about
**running on a QNX 8.0 target** are marked TODO and must stay that
way until the SDP is installed and the QEMU demo is actually run.
Do not add performance comparisons of QNX (QDL §4.6(i)). This draft
uses only statements that are true of the local repository as of
21 November 2026.

Suggested title: **PQGate — a post-quantum update gateway on QNX 8.0**
Suggested track: Automotive & Mobility (confirm on Devpost).

## Inspiration

QNX already sits in front of a lot of vehicle and industrial
software, and those systems will still need to take updates after
classical public-key signatures are retired. The QNX Global
Hackathon is a chance to put a FIPS 204 signature check in the
place QNX is good at — a resource manager, behind a security
policy — instead of burying crypto inside the updater or the
control loop. The project also draws on prior work in
post-quantum cryptography (ML-DSA / Dilithium), with a tight
scope: accept or reject a signed bundle, honestly.

## What it does

PQGate is a signed-update gateway:

1. `pqsign` (on the development host) generates an ML-DSA-65 key
   pair and wraps a firmware or config blob as a versioned bundle
   (header, rollback counter, key id, payload, 3309-byte
   signature).
2. `pqgate` verifies the bundle against a directory of trusted
   public keys, rejects tampering, unknown or wrong keys, and
   rollback, and only then publishes the payload.
3. `mock_ecu` is a dummy control process. It never checks a
   signature; it only loads what the gate has published, and its
   loop keeps running when an update is rejected.

On Linux, this path is already end-to-end: a Unix-socket daemon
stands in for `/dev/pqgate`, and an auth token stands in for a
`secpol` connect allow. A single script, `scripts/demo.sh`,
accepts a valid update and rejects tampered, replayed, wrong-key,
unsigned, and unauthorized requests.

**TODO (QNX target):** On QNX 8.0, `pqgate` is written as a
resource manager at `/dev/pqgate` using `secpol_resmgr_attach`,
with a draft policy (`policy/pqgate.policy`) that grants
`pathspace` and `allow_attach` only to `pqgate_t`, and channel
connect only to `updater_t` and `ecu_t`. This has been
syntax-checked against documented APIs but **has not yet been
compiled with `qcc` or run on QEMU**.

## How we built it

The crypto is a vendored, portable C99 ML-DSA-65 from PQClean’s
`clean` implementation (CC0), plus SHAKE256, with our own
`randombytes` (Linux `getrandom`, otherwise `/dev/urandom`). A
full liboqs port was rejected for the MVP: there is no official
QNX port, and liboqs CMake is awkward to cross-compile (host CPU
feature probes, `getrandom`, size). See `docs/feasibility.md`.

The rest is C99 + CMake. The host build and tests run without the
QNX SDP. The same `pqgate_accept_bundle()` function is called from
`pqgate --check`, the POSIX socket daemon, and the QNX
resource-manager `io_close_ocb` handler (`#ifdef __QNX__`). A
CMake toolchain file is ready for `qcc` (`x86_64` or
`aarch64le`) once the SDP is installed.

## QNX features used

Designed (and implemented in source) for the “Best Use of
QNX-specific Technologies” criteria:

- **Resource manager** at `/dev/pqgate` (`secpol_resmgr_attach`,
  extended OCB, chunked `io_write`, commit on close).
- **Native message passing** — a client `write()` is an `_IO_WRITE`
  message to the gate’s channel; the updater and the gate do not
  share an address space for the verify step.
- **Security policy language** — types, `allow_attach`, channel
  connect, and `mount_point` rules in `policy/pqgate.policy`.
- **procnto abilities** — `pathspace` (and a documented
  `PUBLIC_CHANNEL` request) so only the gate attaches that name.

**TODO:** Confirm each of the above on a QSTI-for-QEMU boot, with
`on -T untrusted_t` actually denied by a pushed policy.

## Challenges

- Shipping a PQC signature without pulling all of liboqs onto a
  toolchain we did not yet have.
- Designing a QNX resource manager so it is likely to compile
  first try, with only public 8.0 docs and no `qcc` on the
  machine (see `docs/qnx-compile-notes.md`).
- Giving a faithful host demo of “unauthorized client denied”
  without pretending a Unix-socket token is `secpol`.
- Staying inside QDL §4.6(i): no published performance bake-offs.

## Accomplishments that we're proud of

- A real ML-DSA-65 sign/verify path with 31 unit checks: valid
  accept, tamper, rollback, wrong key, trust store, persisted
  counter.
- A single host storyboard (`scripts/demo.sh`) that starts the
  gate and the mock ECU, accepts a valid update, rejects the
  failure cases, denies an unauthorized client, and leaves the
  ECU loop running.
- A documented, time-boxed crypto decision and an honest “not
  yet on QNX” status, rather than a README-only resource manager.

## What we learned

Portable C and a narrow algorithm beat a large PQC library when
the deadline is weeks and the RTOS SDK is not in place yet. QNX
security is more than Unix permissions: types, `allow_attach`,
and abilities are the story. Host-first development let us lock
the bundle format and the reject reasons before touching QEMU.

## What's next

1. **TODO:** Accept the QNX Everywhere license, install SDP 8.0,
   boot the QSTI in QEMU, and cross-compile with `qcc`.
2. **TODO:** Deploy the gate, push the policy, and record the
   sub-3-minute video from a real target session.
3. Tighten the policy with `secpolgenerate` after a first boot.
4. Optional: a second attach for `/dev/pqgate-applied`, a Pi 4/5
   recording, and a finished QNX Codelab (see
   `docs/codelab-draft.md`).

## Built with

- C99, CMake
- Vendored PQClean ML-DSA-65 (`clean`) and FIPS 202 SHAKE
- QNX SDP 8.0 resource-manager, `secpol`, and `procmgr_ability`
  APIs (source-level; **TODO: qcc / QEMU**)
- QEMU / QSTI (planned target; official path documented in
  `docs/setup-qnx.md`)
- Apache License 2.0 (project); CC0 (vendored PQClean subset)
