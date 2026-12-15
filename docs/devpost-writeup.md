# PQGate — Devpost submission text (final)

Copy each section into the matching field of the Devpost "Enter a
Submission" form. Everything below is true of the repository as of
14 Dec 2026. Two paths:

- **Path A — QEMU run recorded** (PQGate compiled with `qcc` and run on
  the QSTI): use the **[A]** blocks, category **Automotive & Mobility**.
- **Path B — Linux fallback** (no QNX session recorded): use the
  **[B]** blocks, category **Developer Tooling & Host Tools**. Do not
  claim PQGate ran on QNX.

Rules reminders: public repo with a license file shown in the About
section; build/run instructions naming QNX version, target and
toolchain (README "QNX 8.0 build and run"); public YouTube video under
3 minutes with no third-party music; no QNX performance comparisons
(QDL §4.6(i)).

---

## Project name

PQGate

## Elevator pitch (Devpost limit: 200 characters)

Post-quantum (ML-DSA-65) signed updates for QNX 8.0: a policy-confined
resource manager verifies every bundle and blocks rollback before an
ECU ever sees it.

*(157 characters)*

## Category

- [A] Automotive & Mobility
- [B] Developer Tooling & Host Tools

## Repository URL

https://github.com/tejaschaudhari131/pqgate

## Video URL

(paste the public YouTube link)

## Codelab / tutorial URL (Best Codelab bonus — optional)

Leave blank unless a finished codelab is published. The outline in
`docs/codelab-draft.md` is not finished.

---

## About the project (Markdown field)

### Inspiration

QNX sits under vehicle, medical and industrial software that will keep
receiving updates long after classical public-key signatures (RSA,
ECDSA) are retired because of quantum attacks. NIST standardised
ML-DSA (FIPS 204) in 2024. I wanted to put a post-quantum signature
check in the place QNX is good at — a dedicated resource manager behind
a security policy — instead of burying crypto inside the updater or the
control loop. **[TODO-confirm: Tejas to confirm or delete]** My earlier research includes a survey of post-quantum cryptography, so this was a chance to turn that into running code with a deliberately tight scope.

### What it does

PQGate is a signed-update gateway with three parts:

1. **`pqsign`** (development host) generates an ML-DSA-65 key pair and
   wraps a firmware or configuration blob into a versioned bundle:
   header, monotonic rollback counter, key id (SHAKE256 of the public
   key), payload, and a 3,309-byte ML-DSA-65 signature.
2. **`pqgate`** verifies a bundle against a trust store of public keys
   and rejects tampering, unknown keys, truncated/unsigned input and
   rollback/replay. Only then does it publish the payload.
3. **`mock_ecu`** is a stand-in control loop. It never verifies
   anything; it only loads what the gate has published, and its loop
   keeps running when an update is rejected.

**`scripts/qnx-stage.sh`** is the host-side deployment tool: it signs
the update bundles (valid, next-version, tampered, wrong-key,
unsigned), verifies each one on the host against the staged trust key,
and lays out a QNX target tree — public key, security policy, startup
script with `on -T` type launches, and an `mkifs` buildfile fragment —
plus a manifest with sizes and hashes. The private key never enters the
staged tree.

On QNX 8.0, `pqgate` is a resource manager at `/dev/pqgate`. An
updater `write()`s a bundle to it (native message passing); the gate
verifies on close. The security policy (`policy/pqgate.policy`) gives
only `pqgate_t` the right to attach that name and the `pathspace`
ability, and allows only `updater_t` and `ecu_t` to connect, so a
process running as `untrusted_t` cannot reach the gate at all.

**[A]** In the video, PQGate runs on QNX 8.0 in the QSTI for QEMU: a
valid update is accepted, tampered / replayed / wrong-key bundles are
rejected, and an `untrusted_t` process is denied by the pushed policy
while the mock ECU keeps running. *(Only keep this paragraph if that is
exactly what the recording shows; edit it to match.)*

**[B]** Status, stated plainly: the whole accept/reject path runs end
to end on Linux today (`scripts/demo.sh`, where a Unix socket stands in
for `/dev/pqgate` and an auth token stands in for the `secpol` connect
rule). The QNX resource-manager code is written against the SDP 8.0
documentation and syntax-checked against stub headers, but it has not
yet been compiled with `qcc` or run on a QNX target. The repo contains
the toolchain file, policy, startup and buildfile fragments, and a
staging tool so that step is mechanical once the SDP is installed.

### How I built it

- **C99 + CMake.** The host build and all tests run without the QNX SDP;
  `cmake/qnx.toolchain.cmake` targets `qcc` (`gcc_ntox86_64` or
  `gcc_ntoaarch64le`) with `-D_QNX_SOURCE`, `-lsocket` and `-lsecpol`.
- **Crypto:** a vendored, portable C99 ML-DSA-65 from PQClean's `clean`
  implementation (CC0) plus SHAKE256 — no assembly, no threads — with my
  own `randombytes` that uses the QNX `random` service via
  `/dev/urandom` (Linux uses `getrandom`). I chose this over porting
  liboqs: there is no official liboqs port for QNX, and its CMake
  cross-compile path pulls in host CPU-feature probes
  (`docs/feasibility.md`).
- **One verify path everywhere.** `pqgate_accept_bundle()` is called by
  `pqgate --check`, the Linux socket daemon, and the QNX resource
  manager's `io_close_ocb` handler, so the host tests exercise the same
  logic the target runs.
- **Tests:** 5 CTest targets — 35 unit checks on sign/verify, tamper,
  rollback, wrong key, trust store and persisted counter; the end-to-end
  storyboard; a CLI regression; the QNX staging tool; and a syntax check
  of the QNX path.

### Where to verify the QNX connection

| QNX facility | Where |
| --- | --- |
| Resource manager `/dev/pqgate` | `src/pqgate/resmgr.c` — `dispatch_create_channel`, `iofunc_attr_init`, extended OCB, chunked `io_write`, verify-and-commit in `io_close_ocb` |
| Security policy | `secpol_resmgr_attach()` in `resmgr.c`; `policy/pqgate.policy` (types, `allow_attach`, `channel connect`, `mount_point`); `on -T` launches in `qemu/startup.sh.fragment` |
| procnto abilities | `procmgr_ability()` for `PROCMGR_AID_PATHSPACE` / `PROCMGR_AID_PUBLIC_CHANNEL` in `resmgr.c` |
| Boot image | `qemu/buildfile.fragment`, generated `stage-qnx/pqgate.build` |
| Toolchain | `cmake/qnx.toolchain.cmake` |
| Host tool output for QNX | `scripts/qnx-stage.sh` → `stage-qnx/` + `MANIFEST.txt` |

### Challenges I ran into

- Getting a post-quantum signature onto an RTOS without dragging in a
  large crypto library and its cross-compile problems.
- Writing a QNX resource manager from the public 8.0 docs so it has a
  good chance of compiling first time; the open questions are listed
  honestly in `docs/qnx-compile-notes.md`.
- Showing "unauthorized client denied" on the Linux host without
  pretending a socket token is `secpol`.
- Staying inside the QNX Development License: no published performance
  comparisons.

### Accomplishments that I'm proud of

- A real ML-DSA-65 sign/verify path with an explicit bundle format and
  anti-rollback, covered by 35 unit checks.
- A single storyboard script that accepts a valid update, rejects four
  kinds of bad input, denies an unauthorized client, and shows the ECU
  loop never stops.
- A host tool that turns "sign an update" into a ready-to-deploy QNX
  tree, keeping the private key off the target.
- Clear separation of what runs today and what still needs a QNX target.

### What I learned

Portable C and one narrow algorithm beat a big PQC library when the RTOS
SDK is not on the machine yet. QNX security is more than Unix
permissions: types, `allow_attach`, channel-connect rules and procnto
abilities are what make "only the gate can accept an update" enforceable.
Building host-first let me lock the bundle format and every reject reason
before touching the target.

### What's next

- **[B]** Compile with `qcc` on SDP 8.0, boot the QSTI in QEMU, push the
  policy, and record the target demo.
- Tighten the policy with `secpolgenerate` after a first boot.
- Add the second attach (`/dev/pqgate-applied`) and a Raspberry Pi 5
  bench demo.
- Finish the codelab for `qnx/codelabs`.

## Built with

c, cmake, ml-dsa, fips-204, pqclean, qnx, qnx-sdp-8.0, qnx-secpol,
qnx-resource-manager, qemu, bash, python

## Significantly updated during the Submission Period?

New project: the first commit is 20 Nov 2026 (**TODO-confirm: Tejas to verify the date**), after the 2 Nov 2026
start of the Submission Period. All code was written during the
hackathon (the vendored PQClean files are third-party, CC0, credited in
`NOTICE`).
