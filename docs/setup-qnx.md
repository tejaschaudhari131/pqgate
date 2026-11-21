# Set up QNX SDP 8.0 and run PQGate on QEMU

These steps are for Tejas (or anyone building this project) and
must be done on a **personal** machine: they require creating a
myQNX account and **accepting the QNX Development License (QDL)
yourself**. No one else can accept those terms for you.

Times below are Eastern Time. The license often appears within
about an hour; start this as soon as possible.

**Supported development hosts** (QNX SDP 8.0 GA release notes):
64-bit **Windows 11 or 10**, or **Ubuntu Desktop 22.04 LTS**,
Ubuntu 20.04 LTS, or RHEL 9. QNX SDP is **not** supported on
macOS or on ARM-based development hosts.

This guide does not include OS performance benchmarking.

## 1. Read the license, then request it

1. Read the current non-commercial QDL (v7) PDF before you click
   accept, including **§4.6(i)** (performance-comparison
   publication) and **§14.8** (export / sanctions
   representations):
   [QDL v7 PDF](https://www.qnx.com/download/download/51624/BB_QNX_Development_License_Non-Commercial_License_Class_v7_2025-12-10.pdf).
2. Open the license shortcut: [https://www.qnx.com/getqnx](https://www.qnx.com/getqnx)
   (QNX Everywhere / non-commercial SDP 8.0). The longer landing
   page is
   [QNX Everywhere](https://qnx.software/en/developers/get-started/qnx-everywhere).
3. Create a myQNX account, or log in:
   [https://www.qnx.com/account/index.html](https://www.qnx.com/account/index.html).
4. Complete the QNX Everywhere license form and accept the QDL.
5. In **myQNX License Manager**, **accept** the license into your
   account and **deploy** it to yourself as the user. If you are
   both owner and user, both steps are required before the
   Software Center will serve packages.
6. Wait until the product shows under Registered Products. QNX
   says to allow **up to one hour**. If it still does not appear,
   contact [myqnx@blackberry.com](mailto:myqnx@blackberry.com).

A single-user key may be installed on **up to two** developer
systems at a time, used only by the licensed individual (QDL
§4.2.3).

## 2. Install the QNX Software Center (QSC)

You must have a license assigned before the QSC download will
succeed; otherwise the site may ask you to “Register” with a
serial number.

1. While logged in, open the QSC download group:
   [https://www.qnx.com/download/group.html?programid=29178](https://www.qnx.com/download/group.html?programid=29178).
2. Download the installer for your host (Linux x86_64 or Windows
   x64). Open the **installation note** in Related Documents and
   follow it.
3. Typical launch pattern (confirm against the note, names change
   with QSC versions):

   **Ubuntu 22.04**

   ```bash
   chmod +x qnx-software-center-*.bin
   ./qnx-software-center-*.bin
   ```

   **Windows**

   Run the downloaded `.exe` and finish the wizard.

4. Launch QSC and log in with the same myQNX account. If QSC
   cannot reach the myQNX server, configure the proxy (see
   “Configure your proxy settings” in the
   [QSC user guide](https://www.qnx.com/developers/docs/qsc/com.qnx.doc.qsc.user_guide/topic/install_and_launch.html)).

## 3. Install QNX SDP 8.0

Official flow: *Add, choose, or remove installations* in the
[QSC user guide](https://qnx.com/developers/docs/qsc/com.qnx.doc.qsc.user_guide/topic/add_remove_installations.html).
Need about **4 GB of RAM** free on the host for this step.

1. In QSC, choose **Add Installation** (Welcome screen or Advanced
   tab).
2. Expand **QNX Software Development Platform 8.0** and select the
   **QNX Software Development Platform 8.0** package
   (`com.qnx.qnx800`). Click **Next**.
3. Choose your Everywhere / non-commercial license key. **Next**.
4. Choose the installation folder and name. A common Linux path is
   `~/qnx800`. On the Installation Properties page set
   **Update Policy** to **Conservative** (recommended in the SDP
   8.0.x release notes so you do not silently take experimental
   packages). **Next**.
5. Confirm the package is checked, review the list, and click
   **Finish**. Wait until the Installed tab shows the new SDK
   before starting another installation.
6. Optionally install **QNX Toolkit for VS Code** or QNX
   Momentics IDE (Quickstart Guide: both are used with SDP
   utilities).

If QSC warns that it could not activate the product, follow
“Perform manual product activation” in the same user guide.

## 4. Install the QEMU Quick Start Target Image (QSTI)

1. In QSC, with the SDP 8.0 installation selected, install the
   package **`com.qnx.qnx800.quickstart.qemu`**.
2. Contents usually unpack under
   `~/qnx800/images/qemu`.
3. Run the official unpack script, then you should have a nested
   `qemu` folder (for example `~/qnx800/images/qemu/qemu`):

   ```bash
   # paths are typical; use the location QSC actually used
   cd ~/qnx800/images/qemu
   ./unpack_qemu_image.sh
   ```

4. On Ubuntu, install a QEMU userspace (the QSTI will run with
   the host `qemu-system-x86_64`). The Everywhere QSTI guide also
   discusses building QEMU 10 if you want the graphics stack;
   that is **optional** for PQGate (a serial console is enough):

   ```bash
   sudo apt update
   sudo apt install qemu-system-x86 qemu-kvm
   ```

Official QSTI-for-QEMU guide:
[Getting started](https://www.qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/getting_started.html).

## 5. Boot QEMU and get a shell

```bash
source ~/qnx800/qnxsdp-env.sh
cd ~/qnx800/images/qemu/qemu     # the folder created by unpack
mkqnximage --run
```

Defaults are typically 8 CPUs, 4 GB RAM, 720p, no Vulkan. The
terminal you started QEMU from becomes a **serial console**.

- IP address: run `ifconfig` in that console, or
  `mkqnximage --getip` from a second host terminal in the same
  runtime folder.
- Exit: `Ctrl+A` then `X` in the serial console, or
  `mkqnximage --stop` from the second terminal.

Confirm `/dev/urandom` exists (the QNX `random` service). If it
does not, start the service from the Utilities Reference
(`random` with at least one source, for example `-t -p`) before
running PQGate. PQGate will not fall back to libc `random()`.

## 6. Cross-compile PQGate

On the host, from this repository:

```bash
source ~/qnx800/qnxsdp-env.sh
cmake -S . -B build-qnx \
  -DCMAKE_TOOLCHAIN_FILE=cmake/qnx.toolchain.cmake \
  -DQNX_ARCH=x86_64
cmake --build build-qnx
```

For a Raspberry Pi 4/5 target later, use `-DQNX_ARCH=aarch64le`
and a Pi QSTI/BSP; it is not required for the hackathon demo.

Binaries to deploy: `build-qnx/pqgate`, `build-qnx/mock_ecu`.
`pqsign` can stay on the host (you sign bundles there).

## 7. Deploy and run PQGate on the target

See [qemu/README.md](../qemu/README.md) for IFS / buildfile
fragments and a startup-script sketch. A quick network copy,
once the VM has an address, looks like this (user and paths
depend on the QSTI):

```bash
# On the host, after signing a bundle
./build/pqsign keygen --pk root.pk --sk root.sk
# copy pqgate, mock_ecu, root.pk, a signed bundle, and the policy

# On the target (illustrative)
mkdir -p /etc/pqgate/trust /var/pqgate /tmp/pqg
# place root.pk, binaries, policy, bundle
secpolcompile -o /tmp/secpol.bin /etc/pqgate/pqgate.policy
# include / push the policy as in the System Security Guide, then:
on -T pqgate_t /usr/bin/pqgate \
    --trust /etc/pqgate/trust --state /var/pqgate \
    --applied /var/pqgate/applied.bin --device /dev/pqgate
on -T ecu_t /usr/bin/mock_ecu --applied /var/pqgate/applied.bin --loops 0
on -T updater_t /bin/sh -c 'cat /tmp/update.pqg > /dev/pqgate'
# A process without a connect rule should fail:
on -T untrusted_t /bin/sh -c 'cat /tmp/update.pqg > /dev/pqgate'
```

Refine the policy with `secpolgenerate` after a first successful
boot if `secpolcompile` or `secpolpush` reports missing abilities.

## 8. Helpful official docs

- [QNX Everywhere](https://qnx.software/en/developers/get-started/qnx-everywhere)
- [SDP 8.0 Quickstart — Installation](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.qnxsdp.quickstart/topic/install_host.html)
- [QSTI for QEMU](https://qnx.com/developers/docs/qnxeverywhere/com.qnx.doc.target_images/topic/qsti_qemu/about.html)
- [Writing a resource manager / skeleton](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.neutrino.getting_started/topic/s1_resmgr_skeleton.html)
- [secpol_resmgr_attach](https://qnx.com/developers/docs/8.0/com.qnx.doc.security.system/topic/secpol_resmgr_attach.html)
- [Security policy language](https://www.qnx.com/developers/docs/8.0/com.qnx.doc.security.system/topic/manual/secpol_language.html)
- Hackathon rules and deliverables: [qnx.devpost.com](https://qnx.devpost.com/)
