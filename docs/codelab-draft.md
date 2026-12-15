id: verify-mldsa-update-qnx80-secpol
title: Verify an ML-DSA-65 update on QNX 8.0 with a resource manager and secpol
summary: Build PQGate, a QNX 8.0 resource manager that verifies ML-DSA-65 signed firmware bundles, enforces an anti-rollback counter, and confines access with a security policy, on the QSTI for QEMU.
categories: Security, Getting Started
tags: intermediate
platforms: QEMU
published: YYYY-MM-DD
featured: false
status: draft
authors: Tejas Chaudhari
feedback_link: https://github.com/qnx/codelabs/issues

<!--
DRAFT for a possible contribution to https://github.com/qnx/codelabs
(format: markdown/<id>/<id>.md, metadata per markdown/markdown-template.md).
NOT submitted. Do not open a pull request until (1) Tejas approves and
(2) every on-target step below has been executed for real; steps marked
TODO are untested because PQGate has not yet been built with qcc or run on
QNX. No QNX performance comparisons (QDL 4.6(i)).
-->

# Verify an ML-DSA-65 update on QNX 8.0 with a resource manager and secpol

## Overview
Duration: 2:00

In this codelab you build and run **PQGate**: a resource manager at
`/dev/pqgate` that checks a firmware bundle's **ML-DSA-65** (FIPS 204)
signature, rejects replays with an older or equal rollback counter, and is
reachable only by processes the security policy allows. A mock ECU process
loads only what the gate has published.

You will:

- sign update bundles on the development host with `pqsign`;
- stage a deployment tree with `scripts/qnx-stage.sh`;
- cross-compile PQGate with `qcc` and copy it to the QSTI in QEMU;
- see a valid update accepted, and tampered, replayed, wrong-key and
  truncated bundles rejected;
- (optional) see a process typed `untrusted_t` denied by `secpol`.

This is a hackathon demo, not a production OTA or secure-boot design
(see `SECURITY.md` in the repository for the threat model and limits).

### What you'll need

- A free non-commercial QNX SDP 8.0 licence:
  [get a licence](https://www.qnx.com/getqnx) and
  [how to get the licence](https://qnx.github.io/codelabs/get-non-commercial-qnx-license/).
- QNX Software Center with SDP 8.0 and the
  `com.qnx.qnx800.quickstart.qemu` package installed.
- An Ubuntu 22.04/24.04 host, or Windows 11 with WSL2 Ubuntu
  ([QSTI on QEMU with WSL](https://qnx.github.io/codelabs/qsti-qemu-on-wsl/)).
- `cmake`, `git`, `python3` on the host.
- The PQGate source: <https://github.com/tejaschaudhari131/pqgate> (Apache-2.0).

## Set up the QSTI in QEMU
Duration: 10:00

Follow the official
[QSTI for QEMU guide](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/getting_started.html):

```bash
cd ~/qnx800/images/qemu && ./unpack_qemu_image.sh
source ~/qnx800/qnxsdp-env.sh
cd ~/qnx800/images/qemu/qemu
mkqnximage --run
```

Log in on the serial console as `root` (password `root`). In a second
terminal, from the same folder, get the guest address:

```bash
mkqnximage --getip
```

Check that the entropy device exists (PQGate's key generation runs on the
host, but the target should have the `random` service):

```sh
ls -l /dev/urandom      # if missing: random -t -p
```

## Build the host tools
Duration: 5:00

Signing stays on the development host, so build the host tree first:

```bash
git clone https://github.com/tejaschaudhari131/pqgate.git
cd pqgate
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure     # expect 5/5 passed
```

`ctest` runs the ML-DSA-65 / bundle unit tests, the host storyboard, a CLI
regression, the staging tool, and a stub-header syntax check of the QNX
resource-manager code.

## Cross-compile PQGate for QNX
Duration: 5:00

```bash
source ~/qnx800/qnxsdp-env.sh
cmake -S . -B build-qnx \
  -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake -DQNX_ARCH=x86_64
cmake --build build-qnx
file build-qnx/pqgate build-qnx/mock_ecu
```

The toolchain file selects `qcc` with `-Vgcc_ntox86_64`, `-D_QNX_SOURCE`,
and links `-lsocket -lsecpol`.

**TODO:** confirm a clean `qcc` build and add any fix discovered on the
first real build (`docs/qnx-compile-notes.md`).

## Stage and deploy
Duration: 5:00

```bash
./scripts/qnx-stage.sh                 # -> ./stage-qnx and MANIFEST.txt
grep 'target binaries' stage-qnx/MANIFEST.txt
```

The stage holds the public key, policy, startup fragment, buildfile
fragment and five bundles: `good.pqg`, `good-v2.pqg`, `tampered.pqg`,
`wrongkey.pqg`, `unsigned.pqg`. The private key stays in `./keys/` on the
host.

```bash
IP=<guest ip>
ssh root@$IP 'mkdir -p /data/pqgate'
scp -rp stage-qnx/. root@$IP:/data/pqgate/
ssh root@$IP 'chmod +x /data/pqgate/usr/bin/*; ldd /data/pqgate/usr/bin/pqgate'
```

**TODO:** confirm the copy commands and paths on a real QSTI.

## Start the gate and the mock ECU
Duration: 5:00

Use two ssh sessions on the guest. In both: `export P=/data/pqgate`.

Gate (foreground, so its log is visible):

```sh
mkdir -p $P/var/pqgate
$P/usr/bin/pqgate --device /dev/pqgate --trust $P/etc/pqgate/trust \
    --state $P/var/pqgate --applied $P/var/pqgate/applied.bin
```

Expected: `pqgate: attached /dev/pqgate (write a PQGate bundle, close to commit)`.

Mock ECU:

```sh
$P/usr/bin/mock_ecu --applied $P/var/pqgate/applied.bin --loops 0
```

Expected: `mock_ecu: control loop starting ...` and periodic
`tick N safety loop running` lines.

## Accept a valid update
Duration: 5:00

In a third guest session:

```sh
cd $P/tmp/updates
cat good.pqg > /dev/pqgate
```

Expected: the gate logs `pqgate: accepted update (3381 bytes)` and the ECU
reports that the published firmware is being applied.

**TODO:** paste the real log lines from QEMU.

## Reject bad updates
Duration: 5:00

```sh
cat tampered.pqg > /dev/pqgate    # rejected update: signature verification failed
cat good.pqg     > /dev/pqgate    # rejected update: rollback counter rejected
cat wrongkey.pqg > /dev/pqgate    # rejected update: unknown key id
cat unsigned.pqg > /dev/pqgate    # rejected update: malformed bundle
```

The ECU loop keeps ticking through all rejections.

**TODO:** confirm each message on QNX.

## (Optional) Deny an untrusted process with secpol
Duration: 15:00

Compile the policy as mutable on the host, then ship it in a **separate,
disposable** image at `/proc/boot/secpol.bin` (`secpolpush` reads the policy
from that path). See `docs/fast-path-qnx.md`, Step 8.

```bash
secpolcompile -m -o secpol.bin policy/pqgate.policy
```

Then start the gate as `pqgate_t` and try, from the guest:

```sh
on -T updater_t   /bin/sh -c 'cat $P/tmp/updates/good-v2.pqg > /dev/pqgate'
on -T untrusted_t /bin/sh -c 'cat $P/tmp/updates/good-v2.pqg > /dev/pqgate'
```

Expected: the updater is accepted; `untrusted_t` cannot connect because the
policy has `allow updater_t pqgate_t : channel connect;` but no rule for
`untrusted_t`.

**TODO:** this has not been run; capture the exact error and any missing
abilities reported (`secpolgenerate`).

## Congratulations
Duration: 2:00

You built a QNX resource manager that verifies post-quantum signatures,
enforces anti-rollback, and (optionally) is confined by a security policy.

Next steps:

- tighten the policy with `secpolgenerate` / `secpolmonitor`;
- try the `aarch64le` build on a Raspberry Pi 5 QSTI;
- read `SECURITY.md` for what this demo does not protect against.

Do not publish performance comparisons of QNX (QDL 4.6(i)).

## Before an upstream pull request

- Replace every **TODO** with output captured from a real QNX 8.0 run.
- Add screenshots of the QEMU console.
- Set `published` to the publication date and keep `status: draft` until then.
- Tejas must approve opening the PR (it is posted under his GitHub account).
