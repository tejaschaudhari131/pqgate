# PQGate demo video script (target: 2:40, hard limit < 3:00)

Record **Path A** if PQGate has been compiled with `qcc` and runs on the
QSTI in QEMU. Otherwise record **Path B** (Linux host tool + host gate).
Path B commands below were rehearsed on 14 Dec 2026 and produce the
output shown. Path A commands follow the repo's startup/policy files but
have **not** been run on QNX yet — show only what actually happens.

Rules: under 3 minutes, upload to YouTube as **Public**, no background
music unless royalty-free with permission (silence or your voice is
safest), no third-party logos. Do not show or say any OS performance
comparison (QDL §4.6(i)). Never show a private key's contents.

## Setup before recording (5 min, off camera)

```bash
git clone https://github.com/tejaschaudhari131/pqgate.git && cd pqgate
cmake -S . -B build && cmake --build build -j
ctest --test-dir build --output-on-failure      # expect 5/5 passed
rm -rf /tmp/pqv && mkdir -p /tmp/pqv/state && echo demo-token > /tmp/pqv/token
```

Terminal: dark theme, font 18 pt+, 1920×1080. Three panes (tmux or
three windows side by side): **left = GATE**, **middle = ECU**,
**right = UPDATER**. Screen recorder: OBS (free) or Xbox Game Bar
(Win+Alt+R) on Windows.

On Windows: run everything inside WSL Ubuntu (`wsl`), then the same
commands work.

---

## Path B — Linux fallback (Developer Tooling & Host Tools)

### 0:00–0:15 Title + problem (voice over a title slide or the README)

> "PQGate: post-quantum signed updates for QNX 8.0. Vehicles and
> industrial systems will keep taking updates after RSA and ECDSA are
> broken by quantum computers. PQGate checks every update with ML-DSA-65,
> the NIST FIPS 204 signature, before any control process can load it."

### 0:15–0:40 Architecture (show README architecture block + `policy/pqgate.policy`)

> "On QNX, the gate is a resource manager at /dev/pqgate. Updaters write
> a bundle to it through native message passing. A QNX security policy
> lets only the gate attach that name, and only updater and ECU types
> connect. The ECU never verifies anything — it only loads what the gate
> publishes."

Scroll briefly through `src/pqgate/resmgr.c` showing
`secpol_resmgr_attach` and `io_close_ocb`.

### 0:40–1:05 Host tool: sign + stage for QNX (right pane)

```bash
./scripts/qnx-stage.sh
```

Show on screen: the `wrote ... good.pqg (3381 bytes, counter 1)` lines,
the six verify lines (2 `accepted`, then `signature verification
failed`, `key id does not match public key`, `malformed bundle`,
`rollback counter rejected`), and the MANIFEST listing
`/etc/pqgate/trust/root.pk`, `pqgate.policy`, `startup.sh`,
`pqgate.build`.

> "The host tool signs updates and lays out a ready-to-deploy QNX tree —
> public key, security policy, startup script with typed launches, and an
> mkifs buildfile. The private key never leaves the host."

### 1:05–1:20 Start the gate and the ECU

Left pane:

```bash
./build/pqgate --trust stage-qnx/etc/pqgate/trust --state /tmp/pqv/state \
  --applied /tmp/pqv/applied.bin --socket /tmp/pqv/pqgate.sock \
  --auth-token /tmp/pqv/token
```

Middle pane:

```bash
./build/mock_ecu --applied /tmp/pqv/applied.bin --loops 0 --interval-ms 1000
```

> "On Linux the gate listens on a Unix socket standing in for /dev/pqgate.
> The ECU loop is ticking, waiting for its first image."

### 1:20–1:35 Valid update accepted (right pane)

```bash
S="./build/pqsign submit --socket /tmp/pqv/pqgate.sock --auth-token /tmp/pqv/token --in"
$S stage-qnx/tmp/updates/good.pqg
```

On screen: right `accepted`; left `pqgate: accepted update (3381 bytes)`;
middle `mock_ecu: accepted firmware published (16 bytes) — applying`.

### 1:35–2:15 Four attacks rejected (one line each, keep ECU visible)

```bash
$S stage-qnx/tmp/updates/tampered.pqg   # rejected: signature verification failed
$S stage-qnx/tmp/updates/good.pqg       # rejected: rollback counter rejected   (replay)
$S stage-qnx/tmp/updates/wrongkey.pqg   # rejected: unknown key id
$S stage-qnx/tmp/updates/unsigned.pqg   # rejected: malformed bundle
```

> "One flipped bit — rejected. Replaying the old update — rejected by the
> rollback counter. Signed by someone else's key — rejected. Truncated —
> rejected. And the ECU loop never stopped."

### 2:15–2:30 Unauthorized process (secpol stand-in)

```bash
./build/pqsign submit --socket /tmp/pqv/pqgate.sock --in stage-qnx/tmp/updates/good-v2.pqg
# rejected: access denied
```

> "A client without permission is denied. On QNX that's the security
> policy: an untrusted_t process has no connect rule to the gate. Here on
> Linux a token stands in for it." Briefly show the
> `allow updater_t pqgate_t : channel connect;` line in the policy.

### 2:30–2:45 Close

Show the README status table, then the repo URL.

> "Crypto, bundle format and anti-rollback run end to end today, with 35
> unit checks. The QNX resource manager, policy, toolchain and image
> fragments are in the repo; the next step is the first qcc build on the
> QEMU target. PQGate — Apache 2.0, github.com/tejaschaudhari131/pqgate."

Do **not** say it runs on QNX in Path B.

---

## Path A — on QNX 8.0 in QEMU (only if it really runs)

Off camera: `source ~/qnx800/qnxsdp-env.sh`; `cmake -S . -B build-qnx
-DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake -DQNX_ARCH=x86_64 &&
cmake --build build-qnx`; `./scripts/qnx-stage.sh` (now stages the QNX
binaries; MANIFEST "target binaries" line should name a QNX ELF);
`secpolcompile` the policy; boot the QSTI (`mkqnximage --run`) and copy
`stage-qnx/` to the guest (`mkqnximage --getip`, then scp).

Same timing as Path B, replacing 1:05–2:30 with, on the QNX console:

```sh
secpolpush
sh /etc/pqgate/startup.sh
ls -l /dev/pqgate
pidin | grep -E 'pqgate|mock_ecu'
on -T updater_t   /bin/sh -c 'cat /tmp/updates/good.pqg > /dev/pqgate'
on -T updater_t   /bin/sh -c 'cat /tmp/updates/tampered.pqg > /dev/pqgate'
on -T updater_t   /bin/sh -c 'cat /tmp/updates/good.pqg > /dev/pqgate'      # replay
on -T updater_t   /bin/sh -c 'cat /tmp/updates/wrongkey.pqg > /dev/pqgate'
on -T untrusted_t /bin/sh -c 'cat /tmp/updates/good-v2.pqg > /dev/pqgate'   # expect denied
```

If any step behaves differently from the comment (for example the
policy is not pushed and `untrusted_t` is not denied), say so on camera
or cut that step — do not fake it. Then use the **[A]** text in
`docs/devpost-writeup.md` and update the README status table.
