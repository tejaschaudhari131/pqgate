# Security and threat model

PQGate is a **hackathon MVP**, not a production secure-boot or
OTA product. This document states what the design is meant to
defend against, and what it explicitly does not.

The intended on-target enforcement is a QNX 8.0 resource manager
plus a security policy. Until the SDP is installed and the gate
is run on QEMU, only the **verify path** (signatures, rollback,
trust store) and a **host stand-in** for “unauthorized client”
(an auth token on the POSIX socket) have been demonstrated.

## What PQGate defends against (in scope)

A signed *update bundle* is accepted only if all of the following
hold:

- It is a well-formed PQGate v1 bundle (magic, version, flags,
  reserved bytes, length).
- Its `key_id` matches a public key in the trust directory.
- The ML-DSA-65 (FIPS 204) signature over `header || payload`
  verifies under that key.
- The rollback counter is **strictly greater** than the last
  counter persisted for that key.

A process that is not allowed to talk to the gate should not be
able to deliver a bundle. On QNX that is intended to be a
`secpol` connect deny (`untrusted_t` has no
`allow ... pqgate_t : channel connect`). On the Linux host demo,
clients must present a shared auth token; a missing or wrong
token is rejected as `access denied`. The token is a **stand-in**,
not an equivalent of a QNX security type.

The mock ECU never verifies a signature. It only loads a payload
after the gate has published it.

## STRIDE

| Category | In-scope treatment | Out of scope / residual |
| --- | --- | --- |
| **Spoofing** | Bundles must carry a verifiable ML-DSA-65 signature under a trusted key. Wrong-key and unknown-key bundles are rejected. | Host token is a shared secret, not a process type. No hardware root of trust, no measured boot, no certificate hierarchy. |
| **Tampering** | Any change to the header, payload, or signature fails ML-DSA verify (tested). Payload is published only after success. | No protection of the trust-store files or the counter files against a privileged local attacker who can write them. No authenticated debug channel. |
| **Repudiation** | Not a goal. The gate logs accept/reject on stderr only. | No signed audit log, no secure time source. |
| **Information disclosure** | Secret keys are intended to stay on the signing host (`pqsign`), not on the target. | The portable C implementation is not claimed to be constant-time or side-channel resistant. The host token is a file on disk. |
| **Denial of service** | Malformed, oversized, and unauthorized requests are rejected without publishing a payload. The mock ECU loop is independent of verify failures. | No request-rate limits, no queue bounds beyond the write cap, no guaranteed admission under flood. Not a real-time schedulability analysis. |
| **Elevation of privilege** | On QNX, only `pqgate_t` should attach `/dev/pqgate` (`allow_attach` + `pathspace`). Updater and ECU types are least-privilege sketches. `IOFUNC_PC_CHOWN_RESTRICTED` is set. | The draft policy has not been compiled or pushed. A process that can already write the trust store, the applied path, or the IFS can bypass the gate. No sandbox of `pqsign` on the host. |

## Out of scope (do not claim)

- Production OTA, secure boot, or legal-for-road vehicle software.
- Formal verification, FIPS 140 module validation, or a third-party
  crypto audit of the vendored PQClean code.
- Protection against physical fault injection, JTAG, or a
  compromised procnto / root on the target.
- Confidentiality of the payload (bundles are signed, not
  encrypted).
- Multi-key revocation beyond “delete the `.pk` file,” or
  freshness other than a monotonic counter (no timestamps, no
  challenge-response).
- Equivalence of the host auth token with QNX `secpol`.
- Performance, latency, or Linux-vs-QNX comparisons (QDL §4.6(i)).

## Reporting

This is a local, pre-submission project. If you are the project
owner, treat bugs in verify or policy as blocking for the demo.
There is no public vulnerability-disclosure program yet.
