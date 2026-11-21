#!/usr/bin/env bash
# End-to-end host storyboard for PQGate.
# Exercises: valid accept, tamper / rollback / wrong-key / unsigned reject,
# and an unauthorized client (no auth token) as a stand-in for secpol.
set -euo pipefail

ROOT="${PQGATE_ROOT:-$(cd "$(dirname "$0")/.." && pwd)}"
BINDIR="${PQGATE_BINDIR:-$ROOT/build}"
PQSIGN="${BINDIR}/pqsign"
PQGATE="${BINDIR}/pqgate"
ECU="${BINDIR}/mock_ecu"

for b in "$PQSIGN" "$PQGATE" "$ECU"; do
  if [[ ! -x "$b" ]]; then
    echo "demo.sh: missing binary $b (build the host tree first)" >&2
    exit 2
  fi
done

WORKDIR="${PQGATE_WORKDIR:-$(mktemp -d /tmp/pqgate-demo.XXXXXX)}"
SOCK="$WORKDIR/pqgate.sock"
GATE_LOG="$WORKDIR/pqgate.log"
ECU_LOG="$WORKDIR/ecu.log"
GATE_PID=""
ECU_PID=""

cleanup() {
  local st=$?
  if [[ -n "$ECU_PID" ]] && kill -0 "$ECU_PID" 2>/dev/null; then
    kill "$ECU_PID" 2>/dev/null || true
    wait "$ECU_PID" 2>/dev/null || true
  fi
  if [[ -n "$GATE_PID" ]] && kill -0 "$GATE_PID" 2>/dev/null; then
    kill "$GATE_PID" 2>/dev/null || true
    wait "$GATE_PID" 2>/dev/null || true
  fi
  if [[ "${PQGATE_KEEP_WORKDIR:-}" != "1" ]]; then
    rm -rf "$WORKDIR"
  fi
  exit "$st"
}
trap cleanup EXIT INT TERM

mkdir -p "$WORKDIR/trust" "$WORKDIR/state"
printf 'demo-auth-token\n' > "$WORKDIR/token"
printf 'ecu-firmware-v1\n' > "$WORKDIR/fw.bin"

echo "==> keygen + sign (valid, tampered, wrong-key, unsigned)"
"$PQSIGN" keygen --pk "$WORKDIR/trust/root.pk" --sk "$WORKDIR/root.sk"
"$PQSIGN" sign --pk "$WORKDIR/trust/root.pk" --sk "$WORKDIR/root.sk" \
  --counter 1 --in "$WORKDIR/fw.bin" --out "$WORKDIR/good.pqg"
cp "$WORKDIR/good.pqg" "$WORKDIR/tampered.pqg"
python3 -c "
p='$WORKDIR/tampered.pqg'
d=bytearray(open(p,'rb').read())
d[56] ^= 1
open(p,'wb').write(d)
"
"$PQSIGN" keygen --pk "$WORKDIR/other.pk" --sk "$WORKDIR/other.sk" >/dev/null
"$PQSIGN" sign --pk "$WORKDIR/other.pk" --sk "$WORKDIR/other.sk" \
  --counter 2 --in "$WORKDIR/fw.bin" --out "$WORKDIR/wrongkey.pqg" >/dev/null
# Unsigned / truncated: header-sized junk, not a complete bundle.
head -c 64 "$WORKDIR/good.pqg" > "$WORKDIR/unsigned.pqg"

echo "==> start pqgate daemon + mock_ecu"
"$PQGATE" --trust "$WORKDIR/trust" --state "$WORKDIR/state" \
  --applied "$WORKDIR/applied.bin" --socket "$SOCK" \
  --auth-token "$WORKDIR/token" >"$GATE_LOG" 2>&1 &
GATE_PID=$!

# Wait until the socket exists and accepts connections.
for _ in $(seq 1 50); do
  if [[ -S "$SOCK" ]]; then
    break
  fi
  if ! kill -0 "$GATE_PID" 2>/dev/null; then
    echo "demo.sh: pqgate daemon exited early" >&2
    cat "$GATE_LOG" >&2 || true
    exit 1
  fi
  sleep 0.1
done
if [[ ! -S "$SOCK" ]]; then
  echo "demo.sh: timed out waiting for $SOCK" >&2
  cat "$GATE_LOG" >&2 || true
  exit 1
fi

"$ECU" --applied "$WORKDIR/applied.bin" --loops 0 --interval-ms 100 \
  >"$ECU_LOG" 2>&1 &
ECU_PID=$!

submit() {
  # Runs pqsign submit and records stdout+stderr plus the exit code.
  local out rc
  set +e
  out=$("$PQSIGN" submit --socket "$SOCK" "$@" 2>&1)
  rc=$?
  set -e
  printf '%s\n' "$out"
  return "$rc"
}

expect_reject() {
  local label="$1" needle="$2"
  shift 2
  local out rc
  set +e
  out=$(submit "$@")
  rc=$?
  set -e
  printf '    %s\n' "$out"
  if [[ "$rc" -eq 0 ]]; then
    echo "FAIL: $label was accepted" >&2
    exit 1
  fi
  if ! printf '%s\n' "$out" | grep -q "$needle"; then
    echo "FAIL: $label: expected to see '$needle'" >&2
    exit 1
  fi
  echo "OK: $label rejected ($needle)"
}

echo "==> 1. valid update accepted"
if ! out=$(submit --auth-token "$WORKDIR/token" --in "$WORKDIR/good.pqg"); then
  echo "FAIL: valid update rejected: $out" >&2
  exit 1
fi
printf '    %s\n' "$out"
# Wait for the ECU to notice the published payload.
for _ in $(seq 1 40); do
  if grep -q "accepted firmware published" "$ECU_LOG" 2>/dev/null; then
    break
  fi
  sleep 0.1
done
if ! grep -q "accepted firmware published" "$ECU_LOG"; then
  echo "FAIL: mock_ecu did not observe the applied payload" >&2
  cat "$ECU_LOG" >&2
  exit 1
fi
if ! grep -qx 'ecu-firmware-v1' "$WORKDIR/applied.bin"; then
  echo "FAIL: applied payload mismatch" >&2
  exit 1
fi
echo "OK: valid update accepted and published to mock_ecu"

echo "==> 2. tampered payload rejected"
expect_reject "tampered" "signature verification failed" \
  --auth-token "$WORKDIR/token" --in "$WORKDIR/tampered.pqg"

echo "==> 3. rollback / replay rejected"
expect_reject "rollback" "rollback counter rejected" \
  --auth-token "$WORKDIR/token" --in "$WORKDIR/good.pqg"

echo "==> 4. wrong key rejected"
expect_reject "wrong-key" "unknown key id" \
  --auth-token "$WORKDIR/token" --in "$WORKDIR/wrongkey.pqg"

echo "==> 5. unsigned / truncated rejected"
expect_reject "unsigned" "malformed bundle" \
  --auth-token "$WORKDIR/token" --in "$WORKDIR/unsigned.pqg"

echo "==> 6. unauthorized client (no token; stand-in for secpol deny)"
expect_reject "unauthorized" "access denied" \
  --in "$WORKDIR/good.pqg"

# The ECU loop must still be alive after the rejects.
if ! kill -0 "$ECU_PID" 2>/dev/null; then
  echo "FAIL: mock_ecu exited during the demo" >&2
  cat "$ECU_LOG" >&2
  exit 1
fi
if ! grep -q "safety loop running" "$ECU_LOG"; then
  echo "FAIL: mock_ecu never ticked the safety loop" >&2
  cat "$ECU_LOG" >&2
  exit 1
fi
echo "OK: mock_ecu safety loop still running after rejects"

echo
echo "PQGate host demo: all storyboard steps passed"
echo "  workdir: $WORKDIR"
echo "  gate log: $GATE_LOG"
echo "  ecu log:  $ECU_LOG"
