# Codelab outline (draft)

Aimed at the QNX hackathon **Best Codelab** bonus and a later
contribution to [qnx/codelabs](https://github.com/qnx/codelabs)
([published site](https://qnx.github.io/codelabs/)). Official
codelabs are Markdown under `codelabs/markdown/<id>/` with a
metadata block, written so a reader can finish them hands-on.

This is an **outline only**. Do not open a pull request against
qnx/codelabs until the on-target steps have been walked for
real (they are TODO today). Do not include QNX performance
comparisons (QDL §4.6(i)).

## Proposed metadata

```
id: verify-mldsa-update-qnx80-secpol
title: Verify an ML-DSA update on QNX 8.0 with secpol
summary: Build and run PQGate, a resource manager that verifies
  an ML-DSA-65 signed firmware bundle and confines access with a
  QNX security policy, on the official QEMU Quick Start image.
categories: Security, Getting Started
tags: intermediate
platforms: QEMU
published: YYYY-MM-DD
featured: false
status: draft
authors: Tejas Chaudhari
feedback_link: https://github.com/qnx/codelabs/issues
```

`id` must match the markdown filename when it is submitted
upstream. Adjust `published` on the day of the PR.

## Learning outcome

In about 60–90 minutes the reader will:

- Get (or confirm) a QNX Everywhere SDP 8.0 install and boot the
  QSTI in QEMU.
- Cross-compile PQGate with `qcc` / CMake.
- Sign a bundle with ML-DSA-65 on the host, submit a valid update
  through `/dev/pqgate`, and see a mock ECU apply it.
- Watch tampered, replayed, and wrong-key bundles fail, and see a
  process typed `untrusted_t` denied by `secpol`.

## Pages / steps

### 1. Introduction

What PQGate is, why a resource manager (not a library call in the
updater), and what “done” looks like. Link the repo, Apache-2.0,
and an honest threat-model pointer (`SECURITY.md`). State that
this is a demo, not production OTA.

### 2. System setup

- Supported hosts (Windows 10/11 or Ubuntu 22.04 x86_64; no
  macOS / ARM host).
- Request the free non-commercial license at
  https://www.qnx.com/getqnx and accept the QDL yourself.
- Install QSC + SDP 8.0 (Conservative update policy) and the
  `com.qnx.qnx800.quickstart.qemu` package. Point at
  PQGate’s `docs/setup-qnx.md` rather than duplicating a
  stale wizard.
- `source ~/qnx800/qnxsdp-env.sh`, unpack the QSTI,
  `mkqnximage --run`.
- Confirm a shell and, if needed, the `random` service
  (`/dev/urandom`).

**TODO:** Paste exact, run-once commands from a real install
after Tejas has the SDP, including any QSTI copy/ssh quirks.

### 3. Get the PQGate source and host tools

- Clone the public repo (name TBD) or copy the tree.
- Optional but recommended: build the **host** tools (`pqsign`,
  and the Linux tests) so signing stays on the development
  machine.

```bash
cmake -S . -B build && cmake --build build
./build/pqsign keygen --pk root.pk --sk root.sk
```

### 4. Cross-compile for the QEMU target

```bash
source ~/qnx800/qnxsdp-env.sh
cmake -S . -B build-qnx \
  -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake \
  -DQNX_ARCH=x86_64
cmake --build build-qnx
```

**TODO:** Confirm this is a clean `qcc` build; note any extra
packages (`libsecpol`) or flags discovered on first try
(`docs/qnx-compile-notes.md`).

### 5. Deploy onto the QSTI

Copy `pqgate`, `mock_ecu`, `policy/pqgate.policy`, and
`root.pk` to the guest (scp/ftp or the IFS fragment in
`qemu/`). Create `/etc/pqgate/trust` and `/var/pqgate`.

**TODO:** Fill in the actual QSTI user, paths, and a copy
command that was tested.

### 6. Start the gate and the mock ECU

Compile and push the policy (`secpolcompile`, `secpolpush`),
then:

```
on -T pqgate_t /usr/bin/pqgate --trust /etc/pqgate/trust \
    --state /var/pqgate --applied /var/pqgate/applied.bin
on -T ecu_t /usr/bin/mock_ecu --applied /var/pqgate/applied.bin --loops 0
```

Show `/dev/pqgate` and the ECU loop ticking.

**TODO:** Record the exact `secpolpush` lines that work on the
QSTI, and any extra abilities `secpolgenerate` reports.

### 7. Accept a valid ML-DSA-65 update

On the host, sign a small payload with `--counter 1`. On the
target, as `updater_t`, write the bundle to `/dev/pqgate`.
Expected: gate log `accepted update`; ECU “firmware published”
and the loop still running.

### 8. Reject bad bundles

Repeat with a flipped byte, a replay of counter 1, and a bundle
signed by a second key. Expected messages: signature
verification failed, rollback counter rejected, unknown key id
(or key id mismatch). The ECU must not apply them.

### 9. See secpol deny an unauthorized process

```
on -T untrusted_t /bin/sh -c 'cat /tmp/good.pqg > /dev/pqgate'
```

Expected: connect/open denied. One sentence on why
(`allow updater_t pqgate_t : channel connect` is absent for
`untrusted_t`).

**TODO:** Capture the exact errno / log line from QEMU.

### 10. What you built & next steps

Recap the four QNX features (resource manager, message passing,
security policy, abilities). Point to the threat model, the
draft policy, and optional follow-ups (tighten with
`secpolgenerate`, Raspberry Pi, host `scripts/demo.sh` as a
no-hardware rehearsal). Remind readers not to publish QNX
performance comparisons.

## Assets to add before an upstream PR

- Screenshots or a short clip of QEMU (once it runs).
- Copy-pasteable commands that have been executed, not guessed.
- A troubleshooting box (license delay, missing `/dev/urandom`,
  `secpol_resmgr_attach` failure, `libsecpol` not on the image).
