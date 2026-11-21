# PQGate architecture

## Goal

A small, policy-confined service on QNX 8.0 that is the only
component allowed to accept a software update for a simulated ECU.
The updater never talks to the ECU directly. The ECU never verifies
a signature. A process that is compromised, or simply not typed as
an updater, cannot open the gate.

## Components

| Component | Runs on | Role |
| --- | --- | --- |
| `pqsign` | Development host (Linux/Windows) | Generate an ML-DSA-65 key pair; wrap a payload as a signed PQGate bundle |
| `pqgate` | QNX 8.0 target (QEMU or hardware); POSIX host fallback | Resource manager at `/dev/pqgate`; verify, anti-rollback, publish |
| `mock_ecu` | Same target | Dummy control loop that loads a payload only after the gate publishes it |
| `policy/pqgate.policy` | Compiled with `secpolcompile`, pushed at boot | Types, `allow_attach`, channel connect, `pathspace` ability |
| Trust store | `/etc/pqgate/trust/*.pk` (path is configurable) | Raw ML-DSA-65 public keys |
| Rollback state | `/var/pqgate/state/<key_id>.counter` | Last accepted counter per key |

## Bundle format (v1)

Little-endian. Signature is FIPS 204 ML-DSA-65 with an empty context,
over the header and payload only (not over the signature bytes).

```
+------------------+----------------------------+
| magic "PQGATE1\0"| 8 bytes                    |
| version          | u32le = 1                  |
| flags            | u32le = 0                  |
| rollback_counter | u32le, must be > last      |
| payload_len      | u32le, 1 .. 16 MiB         |
| key_id           | SHAKE256(pk)[:16]          |
| reserved         | 16 zero bytes              |
| payload          | payload_len bytes          |
| signature        | 3309 bytes (ML-DSA-65)     |
+------------------+----------------------------+
```

Public key is 1952 bytes, secret key 4032 bytes. The secret key
never leaves the host signing environment in the intended demo.

## Data path

```mermaid
flowchart LR
    subgraph Host["Development host"]
        Key["ML-DSA-65 key pair"]
        Sign["pqsign"]
        Payload["firmware / config blob"]
        Key --> Sign
        Payload --> Sign
        Sign --> Bundle["signed .pqg bundle"]
    end

    subgraph Target["QNX 8.0 target (QEMU)"]
        Updater["updater_t process"]
        Gate["pqgate resource manager\n/dev/pqgate"]
        Trust["trust store\n*.pk"]
        State["rollback counters"]
        Applied["applied payload file"]
        ECU["mock_ecu\n(ecu_t)"]
        Bad["untrusted / compromised\nprocess"]

        Updater -->|"write bundle\n(QNX message passing)"| Gate
        Trust --> Gate
        State --> Gate
        Gate -->|"accept: publish"| Applied
        Applied --> ECU
        Bad -->|"connect denied\nby secpol"| Gate
    end

    Bundle --> Updater
```

On a Linux host without the SDP, `pqgate` listens on a Unix socket
instead of attaching `/dev/pqgate`. The verify function is the same.

## Verify algorithm

1. Parse the header. Reject bad magic, the wrong version, nonzero
   flags or reserved bytes, and a truncated or oversized payload.
2. Look up `key_id` in the trust directory. Unknown key → reject.
3. Confirm `key_id == SHAKE256(pk)[:16]` for the chosen public key.
4. Reject if `rollback_counter <= last_accepted` for that key.
5. Verify the ML-DSA-65 signature over `header || payload`.
6. On success, write the payload to the applied path and persist
   the new counter. Only then does the mock ECU load it.

Tamper, a classic “unsigned” (truncated) blob, a replay, and a
bundle signed by the wrong key all fail before step 6.

## QNX features used

- **Resource manager.** `secpol_resmgr_attach(..., "/dev/pqgate", ...)`
  with `io_write` accumulating bytes and `io_close_ocb` committing
  the bundle. This is the documented QNX 8.0 skeleton, not a
  hand-rolled `MsgReceive` loop, so POSIX `write()` from a client
  just works.
- **Native message passing.** A `write` to `/dev/pqgate` is a QNX
  `_IO_WRITE` message to the gate’s channel. The updater and the
  gate do not share an address space for the verify step.
- **Security policy language.** Types `pqgate_t`, `updater_t`,
  `ecu_t`, `untrusted_t`. `allow_attach` for `/dev/pqgate`.
  `allow updater_t pqgate_t : channel connect` (and the same for
  `ecu_t`). No connect rule for `untrusted_t`.
- **procnto abilities.** `allow pqgate_t self:ability { pathspace };`
  so only the gate can attach that name. Processes are started
  with `on -T <type> ...`.
- **Microkernel isolation.** The mock ECU keeps its loop running
  whether an update is accepted or rejected. A denied connect does
  not take the control process down.

`secpol_resmgr_attach` falls back to `resmgr_attach` when no
policy file is present, so the binary can be tested before the
policy is pushed.

## Host fallback (`#ifdef __QNX__`)

`src/pqgate/resmgr.c` is a single file:

- Under `__QNX__`, the resource-manager path above.
- Otherwise, a Unix-domain socket with a tiny length-prefixed
  protocol, plus `pqgate --check FILE` for a one-shot verify.

Both call `pqgate_accept_bundle()`.

## Trust and state on disk

```
trust/root.pk          # raw 1952-byte public key (filename is free)
state/<32-hex>.counter # decimal last-accepted counter, one file per key_id
applied.bin            # last successfully verified payload
```

This is deliberately simple for a QEMU demo. It is not a TPM or a
replay-protected NVM design.

## What we will not put in the write-up

No Linux-versus-QNX timing tables, no cycle counts used as a
platform comparison, and no “QNX is N times faster” claims.
QDL §4.6(i) requires BlackBerry’s written approval before
publishing performance comparisons of QNX. The demo talks about
isolation and policy, not speed.
