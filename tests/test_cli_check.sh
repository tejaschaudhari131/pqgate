#!/usr/bin/env bash
# Regression: pqgate --check must accept a valid bundle and reject a replay.
set -euo pipefail
ROOT="${PQGATE_ROOT:-$(cd "$(dirname "$0")/.." && pwd)}"
BINDIR="${PQGATE_BINDIR:-$ROOT/build}"
PQSIGN="${BINDIR}/pqsign"
PQGATE="${BINDIR}/pqgate"
WORKDIR=$(mktemp -d /tmp/pqgate-check.XXXXXX)
trap 'rm -rf "$WORKDIR"' EXIT
mkdir -p "$WORKDIR/trust" "$WORKDIR/state"
"$PQSIGN" keygen --pk "$WORKDIR/trust/root.pk" --sk "$WORKDIR/root.sk" >/dev/null
printf 'check-payload\n' > "$WORKDIR/fw.bin"
"$PQSIGN" sign --pk "$WORKDIR/trust/root.pk" --sk "$WORKDIR/root.sk" \
  --counter 1 --in "$WORKDIR/fw.bin" --out "$WORKDIR/good.pqg" >/dev/null
out=$("$PQGATE" --trust "$WORKDIR/trust" --state "$WORKDIR/state" \
  --applied "$WORKDIR/applied.bin" --check "$WORKDIR/good.pqg")
[[ "$out" == accepted ]] || { echo "FAIL: first --check: $out" >&2; exit 1; }
[[ -f "$WORKDIR/applied.bin" ]] || { echo "FAIL: no applied payload" >&2; exit 1; }
set +e
err=$("$PQGATE" --trust "$WORKDIR/trust" --state "$WORKDIR/state" \
  --applied "$WORKDIR/applied.bin" --check "$WORKDIR/good.pqg" 2>&1)
rc=$?
set -e
[[ "$rc" -ne 0 ]] || { echo "FAIL: replay --check was accepted" >&2; exit 1; }
printf '%s\n' "$err" | grep -q "rollback counter rejected" \
  || { echo "FAIL: replay message: $err" >&2; exit 1; }
echo "OK: pqgate --check accept then rollback"
