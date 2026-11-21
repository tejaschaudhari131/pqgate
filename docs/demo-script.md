# Demo script (under 3 minutes)

A storyboard for the official YouTube video (max 3 minutes,
public). Times are a budget, not a hard cut list. Record from a
QEMU (or VirtualBox) session running QNX 8.0 once the SDP is
installed. Until then, the same accept/reject path can be
rehearsed on Linux with `pqsign` and `pqgate --check`.

Do **not** narrate or on-screen-graph OS performance comparisons
(QDL §4.6(i)).

## Title card (0:00–0:10)

- “PQGate — a post-quantum update gateway on QNX 8.0”
- One line: ML-DSA-65 signed updates, verified by a resource
  manager, confined by a security policy.

## Why this exists (0:10–0:25)

- Over-the-air updates for a vehicle-style ECU will still need to
  be trusted after classical public-key crypto is retired.
- QNX already isolates processes with a microkernel and `secpol`.
  PQGate puts the signature check in a dedicated server at
  `/dev/pqgate`, not inside the updater or the control loop.

## Boot and layout (0:25–0:45)

- Boot the QSTI in QEMU. Show a terminal.
- `ls -l /dev/pqgate` (and optionally `pidin` / `on -T` lines from
  the startup script).
- Point at four types: `pqgate_t` (the gate), `updater_t`,
  `ecu_t` (mock control loop already ticking), `untrusted_t`.

Voice-over: the mock ECU is already in its safety loop and is
waiting for a *published* payload, not for a raw file from the
updater.

## Valid update accepted (0:45–1:20)

- On the host (or a second terminal): show a short `pqsign sign
  --counter 1` command and the bundle size.
- On the target, as `updater_t`: write the bundle to `/dev/pqgate`
  (for example `cat update.pqg > /dev/pqgate`).
- Gate log: `accepted update`.
- Mock ECU: “accepted firmware published — applying”, then the
  loop continues with “image loaded”.

One sentence on what just happened: ML-DSA-65 verified, rollback
counter advanced, payload published.

## Rejects (1:20–2:10)

Run three failures, each one breath long. Keep the ECU loop
visible so it never stops.

1. **Tampered.** Flip a byte of a valid bundle, write it. Gate:
   `signature verification failed`.
2. **Rollback / replay.** Send the already-accepted counter-1
   bundle again. Gate: `rollback counter rejected`.
3. **Unsigned or wrong key.** A truncated file, or a bundle signed
   by a second key that is not in the trust store. Gate: `malformed
   bundle` or `unknown key id` / `key id does not match public key`.

## Compromised process blocked by secpol (2:10–2:40)

- Start a process as `untrusted_t` and have it try to open or
  write `/dev/pqgate`.
- The connect is denied by the policy (no
  `allow untrusted_t pqgate_t : channel connect`).
- Cut back to `mock_ecu`: the control loop is still running.

If the policy has not been pushed in a rehearsal, say so and
show the intended `on -T untrusted_t` command plus the policy
snippet rather than faking a denial.

## Close (2:40–2:55)

- Why QNX: isolation + security policies + a real resource
  manager in the path, not just “we ran Dilithium on an RTOS.”
- Repo + license (Apache-2.0). Say the intended target is QNX 8.0 / QEMU only after that run has actually been recorded (still TODO until the SDP is installed).
- No production claims.

## Shot list / assets

- Terminal font large enough for a 1080p capture.
- One prepared directory with `good.pqg`, `tampered.pqg`,
  `replay.pqg`, `wrongkey.pqg`.
- Startup script already launching `pqgate` and `mock_ecu`.
- A title/end card. No benchmark screenshots.
