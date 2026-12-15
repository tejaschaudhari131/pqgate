# Fast path: PQGate running on QNX 8.0 in QEMU (tonight / tomorrow morning)

Copy-paste runbook for Tejas. **Deadline: Tue 15 Dec 2026, 2:00 PM ET.**
Everything here follows the official QNX quick-start flow; links are in
[References](#references). Commands marked **(unverified)** are written
from the docs and have not been run on a real SDP yet: if one behaves
differently, trust the on-screen error and the fallback in the same step.

Nothing in this repo claims PQGate runs on QNX until you finish
[Step 9](#9-record-evidence-then-update-the-claims).

## Plan and cut-offs (all Eastern Time)

| Step | What | Time | Do it by |
| --- | --- | --- | --- |
| 1 | License at qnx.com/getqnx (you accept the QDL) | 5 min + up to 1 h wait | Mon night, **start now** |
| 2 | WSL2 Ubuntu + QEMU packages | 15 min | Mon night |
| 3 | QNX Software Center + SDP 8.0 + QSTI package | 30-60 min | Mon night |
| 4 | Boot the QSTI in QEMU, ssh in | 15 min | Mon night |
| 5 | Cross-compile PQGate with `qcc` | 10-30 min (first-build fixes) | Mon night / Tue 8 AM |
| 6 | Stage + copy to the guest | 10 min | Tue 9 AM |
| 7 | Run gate, ECU, accept/reject on QNX | 15 min | Tue 9:30 AM |
| 8 | (stretch) secpol policy | 45 min **time-box** | skip if not working by 10:30 AM |
| 9 | Record (<3 min), capture evidence, update README | 45 min | **Tue 11:30 AM latest** |
| 10 | Upload video (Public), commit, publish, Submit | 30 min | **Tue 12:30 PM latest** |

**Go / no-go rule:** if Step 7 has not produced a real `accepted update`
on QNX by **Tue 11:00 AM**, stop and submit **Path B** (Developer
Tooling & Host Tools, no QNX-run claim) exactly as written in
`docs/devpost-writeup.md`. A truthful host-tool entry beats a faked run.
(Official rules allow a host tool that "builds, tests, … or otherwise
supports software targeting QNX 8.0"; Rules §4 "Project Requirements" item 2.)

Your laptop (i5, 8 GB RAM, RTX 3050): QEMU needs **2-4 GB**; the GPU is
irrelevant. Close browsers while QEMU runs. Do **not** use the QNX
Developer Desktop graphics; the demo is serial/ssh only.

---

## 1. License (you must do this yourself)

~5 min plus up to 1 h wait.

1. Read the non-commercial QNX Development License (QDL v7) first.
   Notable: no publishing of QNX performance results (§4.6(i)); this
   project publishes none.
2. Create or log in to a myQNX account: https://www.qnx.com/account/login.html
3. Open **https://www.qnx.com/getqnx**, complete the QNX Everywhere form.
4. When the license arrives: myQNX **License Manager** → **accept**, then
   **deploy to yourself**. Both are required, or Software Center will not
   serve packages. Wait until it shows under *Registered Products*
   (QNX says up to 1 h; problems: myqnx@blackberry.com or the QNX Discord
   help channel https://discord.gg/Jj4EkkrFTT).

Expected: the product appears in myQNX → Registered Products.
Fallback: while waiting, do Steps 2 and 5 host-side prep (clone, host
build, `ctest`); they need no license.

## 2. Windows laptop: WSL2 Ubuntu 24.04 + QEMU (15 min)

QNX's own `mkqnximage` QEMU support is for **Ubuntu hosts**; on Windows the
supported way is WSL (official codelab: *How to Run the QSTI on QEMU using
WSL*). Prerequisites: Windows 11, CPU virtualization enabled in BIOS,
Display Scale 100 % (otherwise the QEMU cursor is off).

PowerShell (admin):

```powershell
wsl --install -d Ubuntu-24.04
```

Reboot if asked. Give WSL enough RAM: create `%UserProfile%\.wslconfig`

```ini
[wsl2]
memory=6GB
processors=4
```

then `wsl --shutdown` and reopen Ubuntu. In Ubuntu:

```bash
sudo apt update && sudo apt upgrade -y
sudo apt install -y build-essential cmake ninja-build python3 git openssh-client \
  qemu-system qemu-system-x86 qemu-kvm libvirt-daemon-system libvirt-clients \
  bridge-utils virt-manager
sudo systemctl enable --now libvirtd
sudo virsh net-start default; sudo virsh net-autostart default
sudo mkdir -p /etc/qemu && echo "allow virbr0" | sudo tee /etc/qemu/bridge.conf
sudo chmod 640 /etc/qemu/bridge.conf && sudo chown root:kvm /etc/qemu/bridge.conf
ls -l /dev/kvm            # must exist
ip link show virbr0       # must exist and be UP
```

Expected: `/dev/kvm` exists; `virbr0` is `state UP`.

If `systemctl` says systemd is not running: add `[boot]\nsystemd=true` to
`/etc/wsl.conf`, `wsl --shutdown`, reopen.

**Fallbacks**
- *No `/dev/kvm`:* enable virtualization in BIOS. Without KVM, remove
  `--enable-kvm` and `--cpu host,...` from the QEMU command in Step 4 (works,
  very slow: allow 5+ min to boot).
- *`virbr0` missing / bridge networking fails in WSL:* use user-mode
  networking in Step 4 (`-netdev user,...,hostfwd=tcp::2222-:22`).
- *Prefer native Linux:* a Ubuntu 22.04/24.04 live USB / dual boot is the
  officially supported host and skips every WSL quirk; same commands.
- *Native Windows instead:* SDP 8.0 runs on Windows 10/11, and
  `mkqnximage --type=vbox|vmware` works there (VirtualBox x86_64 targets
  are accepted per the hackathon Discussions). If Windows blocks `qcc.exe`
  (Smart App Control, Code Integrity 3077/3033) QNX has no signed fix; use
  WSL/Ubuntu instead.

## 3. QNX Software Center + SDP 8.0 + QSTI image (30-60 min)

1. Download **QNX Software Center (QSC) for Linux** from
   https://www.qnx.com/download/group.html?programid=29178 (needs the
   deployed license). Install it in WSL:
   ```bash
   chmod +x qnx-software-center-*.bin && ./qnx-software-center-*.bin
   ```
   QSC is a GUI app; on Windows 11 WSLg shows it. Launch with
   `~/qnx/qnxsoftwarecenter/qnxsoftwarecenter` (path may differ; use what the
   installer prints). Sign in with myQNX, activate the license.
2. In QSC: **Add Installation** → **QNX Software Development Platform
   8.0** → install to `~/qnx800`. Also tick the package
   **`com.qnx.qnx800.quickstart.qemu`** (the QSTI for QEMU). Download is
   several GB; start it, then do Step 5 prep while it runs.
3. Verify:
   ```bash
   source ~/qnx800/qnxsdp-env.sh
   which qcc secpolcompile mkqnximage     # all three must resolve
   qcc -V 2>&1 | head -20                 # lists gcc_ntox86_64, gcc_ntoaarch64le
   ```

Expected: `qnxsdp-env.sh` prints `QNX_HOST=…` / `QNX_TARGET=…` lines (and
`MAKEFLAGS=…`); `qcc -V` lists `gcc_ntox86_64`.

**Fallbacks**
- *QSC asks for a password you can't type / "Register" asks for a serial:* the
  license is not deployed to your user yet: Step 1 (accept **and** deploy).
- *WSLg GUI fails:* run QSC on Windows, install SDP to a Windows path, then
  copy `…/images/qemu` into WSL with Explorer (official WSL codelab does this);
  keep **qcc** on whichever OS you will build PQGate on (you need `qcc`,
  `secpolcompile`, and the QSTI; they can be on different OSes if needed:
  cross-compile on Windows with the SDP's `qnxsdp-env.bat` is also fine).
- *Download stalls:* resume in QSC; or ask in the QNX Discord help channel.

## 4. Boot the QSTI in QEMU (15 min)

```bash
cd ~/qnx800/images/qemu && ./unpack_qemu_image.sh     # creates ./qemu
source ~/qnx800/qnxsdp-env.sh
cd ~/qnx800/images/qemu/qemu
mkqnximage --run            # official default: 8 CPUs, 4 GB, GUI + serial
```

Expected: QEMU window with the QNX welcome screen; your terminal becomes the
**serial console** (log in as `root`, password `root`). Exit: `Ctrl-A x`,
or `mkqnximage --stop` from another terminal in the same folder.

On an 8 GB laptop use the explicit command instead (lower CPU/RAM; from the
official *Additional QEMU specifications* page, Intel shown, use
`host-phys-bits-limit=40` on AMD):

```bash
cd ~/qnx800/images/qemu/qemu
sudo qemu-system-x86_64 --enable-kvm \
  -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 \
  -netdev bridge,br=virbr0,id=net0 \
  -device virtio-net-pci,netdev=net0,mac=52:54:00:91:01:ea \
  -pidfile output/qemu.pid -nographic -kernel output/ifs.bin \
  -serial mon:stdio \
  -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
  -vga none -smp 4 -m 3G --cpu host,host-phys-bits-limit=39
```

`-nographic` + `-serial mon:stdio` = no GUI, console in this terminal; that is
all the demo needs. Leave it running. In a **second** Ubuntu terminal:

```bash
cd ~/qnx800/images/qemu/qemu && source ~/qnx800/qnxsdp-env.sh
IP=$(mkqnximage --getip); echo $IP          # e.g. 192.168.122.x
ssh root@$IP uname -a                       # password: root
```

Expected: `uname -a` prints a line starting `QNX`, release `8.0.0`.
(Capture this line; it is the first piece of evidence.)

On the console confirm entropy: `ls -l /dev/urandom` exists. If not:
`random -t -p` (see `qemu/README.md`).

**Fallbacks**
- *`--getip` hangs / no IP (WSL bridge):* switch to user networking: replace
  the `-netdev bridge…` line with
  `-netdev user,id=net0,hostfwd=tcp::2222-:22` and use
  `ssh -p 2222 root@127.0.0.1` and `scp -P 2222` below. (`sshd` is expected
  on the QSTI **(unverified)**; if it refuses, use the self-hosted route in
  Step 5 fallback.)
- *Black screen / hang at boot:* run with the default `mkqnximage --run`
  first; reduce `-smp 2`; remove `--cpu host…`.
- *Need another shell without ssh:* the QSTI image has the Developer Desktop
  with a Terminal; also usable.

## 5. Build PQGate: host tools + `qcc` cross-compile (10-30 min)

```bash
cd ~ && git clone https://github.com/tejaschaudhari131/pqgate.git && cd pqgate
# host tree (pqsign + tests), no SDP needed
cmake -S . -B build && cmake --build build -j && ctest --test-dir build --output-on-failure
# QNX cross build
source ~/qnx800/qnxsdp-env.sh
cmake -S . -B build-qnx -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake -DQNX_ARCH=x86_64
cmake --build build-qnx -j 2>&1 | tee /tmp/qnx-build.log
file build-qnx/pqgate build-qnx/mock_ecu
```

Expected: host `ctest` 5/5 passed. `file` reports an **ELF 64-bit … x86-64**
binary for QNX (the string differs from Linux; you may see `QNX`/`NTO`
wording or just a generic ELF). **Save `/tmp/qnx-build.log`**.

First `qcc` build is where compile errors may appear. The suspects are
listed in `docs/qnx-compile-notes.md` (resmgr headers, `secpol_resmgr_attach`
signature, `-lsecpol`, `IOFUNC_OCB_T`). Typical fixes:

- header/prototype mismatch → open the first error, fix `src/pqgate/resmgr.c`
  only (the `#ifdef __QNX__` section), rebuild;
- `cannot find -lsecpol` → `find $QNX_TARGET -name 'libsecpol*'`, then add its
  directory via `-DCMAKE_EXE_LINKER_FLAGS=-L<dir>`;
- never edit crypto in `third_party/`.

Commit each real fix separately (`git commit -am "qcc: <what>"`).

**Fallbacks**
- *Cross-compile stuck after ~45 min:* build **on the target** (QNX's
  self-hosted route; no cross-compile). The QSTI includes `qcc`/`clang` and the
  Developer Desktop **(per QNX Everywhere docs)**: `scp -r ~/pqgate root@$IP:/data/`,
  then on the guest `cd /data/pqgate && cmake -S . -B build-qnx
  -DQNX_ARCH=x86_64 && cmake --build build-qnx`. If `cmake` is missing on the
  guest try `apk add cmake make` **(unverified)**; otherwise compile with
  `qcc` directly: `qcc -Vgcc_ntox86_64 -D_QNX_SOURCE -std=gnu99 -Iinclude -Isrc
  -Ithird_party/pqclean/common -Ithird_party/pqclean/crypto_sign/ml-dsa-65/clean
  <files from CMakeLists.txt> -lsocket -lsecpol -o pqgate`.
- *Still failing:* ask in the QNX Discord #help with the first error line; meanwhile
  go to Path B.

## 6. Stage and copy to the guest (10 min)

`scripts/qnx-stage.sh` signs the demo bundles (private key stays in `./keys/`,
gitignored), verifies them on the host, and picks up `build-qnx/` binaries.

```bash
cd ~/pqgate && ./scripts/qnx-stage.sh           # -> ./stage-qnx
grep 'target binaries' stage-qnx/MANIFEST.txt    # must NOT say "host-only"
```

QSTI/`mkqnximage` images keep `/` read-only-ish (`/system`, writable `/data`),
so deploy under **`/data/pqgate`** and run with explicit paths:

```bash
IP=$(cd ~/qnx800/images/qemu/qemu && source ~/qnx800/qnxsdp-env.sh && mkqnximage --getip)
ssh root@$IP 'mkdir -p /data/pqgate'
scp -rp stage-qnx/. root@$IP:/data/pqgate/       # add -O if scp complains about sftp
ssh root@$IP 'ls -lR /data/pqgate | head -40; chmod +x /data/pqgate/usr/bin/*'
```

Expected: `/data/pqgate/usr/bin/{pqgate,mock_ecu}`,
`/data/pqgate/etc/pqgate/trust/root.pk` (1952 bytes),
`/data/pqgate/tmp/updates/{good,good-v2,tampered,wrongkey,unsigned}.pqg`.
`good.pqg` is 3381 bytes.

Check the runtime libs (`libsecpol` must exist on the target):

```bash
ssh root@$IP 'ldd /data/pqgate/usr/bin/pqgate'
```

If `libsecpol.so` is not found: copy it from the SDP
(`find $QNX_TARGET -name 'libsecpol.so*'`) to `/data/pqgate/lib/` and run with
`LD_LIBRARY_PATH=/data/pqgate/lib` in the next step.

**Fallback (no scp/ssh):** in the host terminal run
`python3 -m http.server 8000` in `stage-qnx/` and on the guest console
`ftp`/`wget`/`curl` the files if present **(unverified)**; or build on target
(Step 5 fallback), which also makes the files local.

## 7. Run PQGate on QNX and show accept / reject (15 min)

Open **three** ssh sessions (`ssh root@$IP`, password `root`), plus the serial
console if you want it on screen. In each: `export P=/data/pqgate`.

**Terminal A: the gate** (resource manager, foreground so logs are visible):

```sh
mkdir -p $P/var/pqgate
$P/usr/bin/pqgate --device /dev/pqgate --trust $P/etc/pqgate/trust \
    --state $P/var/pqgate --applied $P/var/pqgate/applied.bin
```

Expected (stderr): `pqgate: attached /dev/pqgate (write a PQGate bundle, close to commit)`.
A line about `procmgr_ability(PATHSPACE/PUBLIC_CHANNEL)` failing is non-fatal.
Then in Terminal C: `ls -l /dev/pqgate` shows the node.

**Terminal B: the mock ECU** (control loop that never verifies):

```sh
$P/usr/bin/mock_ecu --applied $P/var/pqgate/applied.bin --loops 0
```

Expected: `mock_ecu: control loop starting (watching …)` then `tick N safety loop running` lines.

**Terminal C: the updater**:

```sh
cd $P/tmp/updates
cat good.pqg      > /dev/pqgate    # A: "pqgate: accepted update (3381 bytes)"; B: "accepted firmware published (16 bytes)"
cat tampered.pqg  > /dev/pqgate    # A: "rejected update: signature verification failed"
cat good.pqg      > /dev/pqgate    # A: "rejected update: rollback counter rejected"
cat wrongkey.pqg  > /dev/pqgate    # A: "rejected update: unknown key id"
cat unsigned.pqg  > /dev/pqgate    # A: "rejected update: malformed bundle"
```

The shell's `cat` may print `Operation not permitted`/`Bad message` on rejects:
the gate log in Terminal A is the evidence (see compile-notes item 4). The ECU
loop in Terminal B must keep ticking throughout.

Do **not** run `good-v2.pqg` as "untrusted" without a policy: with no policy
it is simply a valid update (counter 2) and will be accepted. Use it either as
a second *valid* update, or in Step 8.

If something differs from the comments above, **write down what really
happened**; the video and README must match reality.

**Fallbacks**
- `pqgate: dispatch_create_channel failed` / attach error → run as root; read the
  exact `strerror`, fix `resmgr.c`, rebuild (Step 5). Common: needs `procmgr`
  abilities; as root they are normally present.
- Gate runs but `cat` hangs → write in smaller chunks:
  `dd if=good.pqg of=/dev/pqgate bs=4096`; note it in the write-up.
- Rejections print but ECU never ticks → check `--applied` path is identical in
  A and B.

## 8. (Stretch, time-box 45 min) Show the security policy denying `untrusted_t`

This is the "secpol" half of the story. **Do not push a policy onto a system you
cannot reboot**: QNX warns a bad policy can lock you out, and `secpolpush`
only accepts a policy located at **`/proc/boot/secpol.bin`**, i.e. baked into the
boot image. Compile **mutable** (`-m`) so you can iterate.

```bash
source ~/qnx800/qnxsdp-env.sh
secpolcompile -m -o ~/pqgate/stage-qnx/secpol.bin ~/pqgate/policy/pqgate.policy
mkqnximage --help=policy        # read how --policy / snippets work in your SDP
```

Then build a **separate** disposable image (not the QSTI) so a bad policy costs
you nothing: `mkdir ~/pqimg && cd ~/pqimg && mkqnximage --type=qemu
--arch=x86_64 --build`, add to `local/snippets/ifs_files.custom`
`/proc/boot/secpol.bin=/home/<you>/pqgate/stage-qnx/secpol.bin`, and to
`local/snippets/ifs_start.custom` the line `secpolpush` (before the startup
script), plus `data_files.custom` for `stage-qnx` content **(all unverified)**.
Run it with `mkqnximage --run`, start the gate with `on -T pqgate_t …`, the
updater as `on -T updater_t …` and the denied client as
`on -T untrusted_t …` (see `qemu/startup.sh.fragment`).

Expected if it works: updater accepted; `untrusted_t` `cat` fails with
a permission error and the gate logs nothing. If the policy reports
missing abilities, loosen with `secpolgenerate`/`secpolmonitor` rather than guessing.

**If not working by 10:30 AM: skip it.** In the video say plainly that the
policy file is in the repo but was not enforced in this run. Never fake the denial.

## 9. Record evidence, then update the claims

Do this **before** recording so the video and repo agree.

```bash
mkdir -p ~/pqgate/docs/evidence && cd ~/pqgate
{ echo "# captured $(date)"; ssh root@$IP uname -a; } > docs/evidence/qnx-uname.txt
cp /tmp/qnx-build.log docs/evidence/qcc-build.log
```

Paste the terminal A/B/C output of Step 7 into `docs/evidence/qnx-run-output.txt`
(select in terminal, or `script` / `tee`). Keep **no private keys** (the
`keys/` dir is gitignored) and **no timing/latency numbers** (QDL §4.6(i)).

Only after a real accepted + rejected run on QNX:

1. README **Status** table: change the two rows "Not yet compiled with qcc…" and
   "Demo on QEMU … Not yet run" to e.g. `Compiled with qcc (SDP 8.0.x) and run on
   the QSTI for QEMU on <date>; evidence in docs/evidence/`, and state exactly
   which of: attach `/dev/pqgate`, accept, reject types, policy denial actually worked.
2. `docs/devpost-writeup.md`: switch to Path **A** blocks, category
   **Automotive & Mobility** (or keep Developer Tooling), and delete anything
   that you did not see happen (for example policy denial if Step 8 was skipped).
3. Record the SDP version from `qcc -V`/QSC in the build instructions
   (QNX version, target, toolchain are required by the rules).
4. `git add docs README.md && git commit -m "Record real QNX 8.0 QEMU run"`.

### Record the video (< 3:00, public on YouTube)

Follow `docs/demo-script.md` **Path A**. Practicalities:

- **OBS Studio** (free) on Windows: Sources → *Window Capture* of Windows Terminal
  (WSL) → 1920×1080, 30 fps, MP4/MKV → remux to MP4. Alternative: Xbox Game Bar
  `Win+Alt+R`, or `Win+G`. Mic only; **no music**; no third-party logos.
- Terminal font 18 pt+, dark theme; three panes: **gate | ECU | updater**
  (Windows Terminal split panes: `Alt+Shift+D`).
- Order (target 2:30): 0:00 title + one-line problem · 0:15 `uname -a` showing `QNX`
  and `ls -l /dev/pqgate` · 0:35 `file build-qnx/pqgate` and the 5 `ssh`/`scp`
  commands · 0:55 start gate + ECU · 1:10 `good.pqg` accepted · 1:30 tampered,
  replay, wrong key, unsigned rejected · 2:10 policy denial **only if real**
  · 2:25 README status + repo URL.
- Do not show or say any performance number or Linux-vs-QNX comparison. Do not show
  `keys/root.sk`.
- Rehearse once off camera; keep the take under 3:00. Judges need not watch beyond 3:00.

Upload to YouTube yourself: **Visibility = Public**, title/description from
`/workspace/qnx/submission-pack.md` (to be added).

## 10. Publish and submit (your decisions)

1. Repo public at https://github.com/tejaschaudhari131/pqgate, Apache-2.0 in the
   About section (license file at repo top).
2. Devpost: category, repo URL, YouTube URL, description (`docs/devpost-writeup.md`),
   build/run instructions naming **QNX SDP 8.0.x, QEMU x86_64 QSTI, qcc
   `gcc_ntox86_64`**, then press **Submit** before **2:00 PM ET**. A saved draft is
   not a submission.

## Fallback summary

| Problem | Do this |
| --- | --- |
| License slow | Prepare host work (Steps 2, 5 host half); ask the QNX Discord help channel |
| No KVM / slow QEMU | Run without `--enable-kvm`; or Ubuntu live USB; or VirtualBox on Windows |
| Bridge networking broken | `-netdev user,hostfwd=tcp::2222-:22` + `ssh -p 2222` |
| `qcc` compile errors | Fix `resmgr.c` per `docs/qnx-compile-notes.md`; else build on target |
| `libsecpol` missing on target | Copy from `$QNX_TARGET` + `LD_LIBRARY_PATH` |
| Policy won't load / locks you out | Disposable image only; skip Step 8; say so in the video |
| Nothing runs on QNX by 11 AM | Submit **Path B** (host tool), no QNX-run claim |

## References

- QNX Everywhere / license: https://www.qnx.com/getqnx , https://qnx.software/en/developers/get-started/qnx-everywhere
- SDP 8.0 Quick Start Guide: https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/about.html
- QSTI for QEMU (get image, launch, navigate): https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/getting_started.html
- Additional QEMU specifications: https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/additional_specs.html
- Codelab, QSTI on QEMU with WSL: https://qnx.github.io/codelabs/qsti-qemu-on-wsl/
- Codelab, QSTI on QEMU with Ubuntu: https://qnx.github.io/codelabs/setup-qsti-qemu-on-ubuntu/
- Codelab, get the non-commercial license: https://qnx.github.io/codelabs/get-non-commercial-qnx-license/
- `mkqnximage`: https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/m/mkqnximage.html
- `secpolcompile`: https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.utilities/topic/s/secpolcompile.html ; `secpolpush`: …/topic/s/secpolpush.html
- Self-hosted Developer Desktop: https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.qdd/topic/about.html
- Hackathon rules and Discussions: https://qnx.devpost.com/rules , https://qnx.devpost.com/forum_topics
