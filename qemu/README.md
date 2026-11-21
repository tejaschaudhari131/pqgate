# QEMU notes for PQGate

The official path is the **QSTI for QEMU** that ships with QNX
Everywhere (`com.qnx.qnx800.quickstart.qemu`), not a from-scratch
IFS. Use that image first, then add PQGate binaries with `scp` /
`ftp` or by extending a buildfile.

Host setup, license, and `mkqnximage --run` are documented in
[docs/setup-qnx.md](../docs/setup-qnx.md). Paths such as
`~/qnx800` are placeholders for the directory QSC used.

## Randomness

PQGate reads `/dev/urandom` (then `/dev/random`) on QNX. The
QSTI usually already runs the `random` service. If the device
node is missing, start it with at least one entropy source, for
example:

```
random -t -p
```

See `random` in the QNX Utilities Reference. Do not use libc
`rand` / `random` for signatures.

## Deploy onto a running QSTI

1. Cross-compile for `x86_64` (see the repo README).
2. From a second host terminal in the QEMU runtime folder, get
   the guest address: `mkqnximage --getip`.
3. Copy `pqgate`, `mock_ecu`, `policy/pqgate.policy`, and a
   trusted `root.pk` (generated on the host with `pqsign keygen`)
   onto the guest. The QSTI’s default user, shell, and file-copy
   tools vary; SSH or `ftp` may already be enabled. If they are
   not, drop the files into an IFS as in the next section.
4. On the guest, compile and push the policy, then start the
   processes with `on -T` as in `startup.sh.fragment`.

## Adding PQGate to an IFS / buildfile

`buildfile.fragment` is a snippet to merge into a QNX image
buildfile (`mkifs`) once you are comfortable customizing the
QSTI or a BSP image. Paths on the left are in the image; paths
on the right are on the development host and must be edited to
match your build directory.

`startup.sh.fragment` is the corresponding boot-script fragment
(`once`, `on -T`, `secpolpush`).

Until SDP is installed these files cannot be compiled into a
real `.ifs` here. They exist so that step is mechanical later.

## Networking

The serial console of `mkqnximage --run` is enough for the demo.
If you need a second shell, use the guest IP. Do not publish
network-stack latency or host-vs-guest comparisons.

## Raspberry Pi

A Pi 4/5 (8 GB) is a nicer “ECU on the bench” video but is not
required. The same `-DQNX_ARCH=aarch64le` toolchain and this
policy apply; use the official Pi QSTI / BSP instead of the
x86_64 QEMU image.
