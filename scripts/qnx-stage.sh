#!/usr/bin/env bash
# qnx-stage.sh — host tool: prepare a PQGate deployment for a QNX 8.0 target.
#
# Runs on a Linux development host. It does NOT need the QNX SDP.
# It generates a demo ML-DSA-65 root key, signs a firmware payload,
# builds the reject-case bundles used in the demo, verifies them on
# the host, and lays out a staging tree whose paths match
# qemu/buildfile.fragment and qemu/startup.sh.fragment, so the files
# can be copied onto a QNX 8.0 target (QSTI for QEMU or a Pi) or
# merged into an IFS with mkifs.
#
# If QNX cross-compiled binaries exist (build-qnx/pqgate, mock_ecu),
# they are staged too; otherwise the stage is marked "host-only".
#
# The private signing key stays OUTSIDE the stage directory (keys/,
# gitignored). Only the public key goes to the target.
#
# Usage: scripts/qnx-stage.sh [STAGE_DIR] [PAYLOAD_FILE]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BINDIR="${PQGATE_BINDIR:-$ROOT/build}"
QNX_BINDIR="${PQGATE_QNX_BINDIR:-$ROOT/build-qnx}"
STAGE="${1:-$ROOT/stage-qnx}"
PAYLOAD="${2:-}"
KEYDIR="${PQGATE_KEYDIR:-$ROOT/keys}"
PQSIGN="$BINDIR/pqsign"

[[ -x "$PQSIGN" ]] || { echo "qnx-stage: build the host tree first (missing $PQSIGN)" >&2; exit 2; }

rm -rf "$STAGE"
mkdir -p "$STAGE/usr/bin" "$STAGE/etc/pqgate/trust" "$STAGE/var/pqgate" \
         "$STAGE/tmp/updates" "$KEYDIR"
chmod 700 "$KEYDIR"

echo "==> demo root key (private key kept in $KEYDIR, not staged)"
if [[ ! -f "$KEYDIR/root.sk" ]]; then
  "$PQSIGN" keygen --pk "$KEYDIR/root.pk" --sk "$KEYDIR/root.sk"
else
  echo "reusing existing $KEYDIR/root.pk"
fi
cp "$KEYDIR/root.pk" "$STAGE/etc/pqgate/trust/root.pk"

if [[ -z "$PAYLOAD" ]]; then
  PAYLOAD="$STAGE/tmp/updates/fw-v1.bin"
  printf 'ecu-firmware-v1\n' > "$PAYLOAD"
fi

U="$STAGE/tmp/updates"
echo "==> sign update bundles for the target"
"$PQSIGN" sign --pk "$KEYDIR/root.pk" --sk "$KEYDIR/root.sk" --counter 1 --in "$PAYLOAD" --out "$U/good.pqg"
"$PQSIGN" sign --pk "$KEYDIR/root.pk" --sk "$KEYDIR/root.sk" --counter 2 --in "$PAYLOAD" --out "$U/good-v2.pqg"
cp "$U/good.pqg" "$U/tampered.pqg"
python3 - "$U/tampered.pqg" <<'PY'
import sys
p = sys.argv[1]
d = bytearray(open(p, 'rb').read())
d[56] ^= 1
open(p, 'wb').write(d)
PY
TMPK="$(mktemp -d)"
"$PQSIGN" keygen --pk "$TMPK/other.pk" --sk "$TMPK/other.sk" >/dev/null
"$PQSIGN" sign --pk "$TMPK/other.pk" --sk "$TMPK/other.sk" --counter 3 --in "$PAYLOAD" --out "$U/wrongkey.pqg" >/dev/null
rm -rf "$TMPK"
head -c 64 "$U/good.pqg" > "$U/unsigned.pqg"

echo "==> host-side verify against the staged trust key"
check() { # name expected(ok|fail) counter_was
  local n="$1" want="$2" cw="$3" out rc=0
  out="$("$PQSIGN" verify --pk "$STAGE/etc/pqgate/trust/root.pk" --counter-was "$cw" --in "$U/$n" 2>&1)" || rc=$?
  if [[ "$want" == ok && $rc -eq 0 ]] || [[ "$want" == fail && $rc -ne 0 ]]; then
    printf '  %-14s expect=%-4s counter_was=%s  %s\n' "$n" "$want" "$cw" "$(echo "$out" | tail -1)"
  else
    echo "qnx-stage: unexpected verify result for $n (rc=$rc): $out" >&2; exit 1
  fi
}
check good.pqg      ok   0
check good-v2.pqg   ok   1
check tampered.pqg  fail 0
check wrongkey.pqg  fail 0
check unsigned.pqg  fail 0
check good.pqg      fail 1   # replay of counter 1 after counter 1 was applied

echo "==> QNX policy, startup and buildfile fragments"
cp "$ROOT/policy/pqgate.policy" "$STAGE/etc/pqgate/pqgate.policy"
cp "$ROOT/qemu/startup.sh.fragment" "$STAGE/etc/pqgate/startup.sh"
sed -e "s#=build-qnx/#=$QNX_BINDIR/#" -e "s#=policy/#=$ROOT/policy/#" \
    -e "s#=keys/root.pk#=$STAGE/etc/pqgate/trust/root.pk#" \
    "$ROOT/qemu/buildfile.fragment" > "$STAGE/pqgate.build"

TARGET="host-only (no QNX binaries found in $QNX_BINDIR; build them with cmake/qnx.toolchain.cmake)"
if [[ -x "$QNX_BINDIR/pqgate" && -x "$QNX_BINDIR/mock_ecu" ]]; then
  cp "$QNX_BINDIR/pqgate" "$QNX_BINDIR/mock_ecu" "$STAGE/usr/bin/"
  TARGET="$(file -b "$STAGE/usr/bin/pqgate" 2>/dev/null || echo 'QNX binaries staged')"
fi

{
  echo "PQGate QNX 8.0 deployment stage"
  echo "generated: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "target binaries: $TARGET"
  echo "algorithm: ML-DSA-65 (FIPS 204)"
  echo
  echo "files (target path = path under this directory):"
  (cd "$STAGE" && find . -type f ! -name MANIFEST.txt | sort | while read -r f; do
     printf '  %-34s %6s bytes  sha256 %s\n' "${f#.}" "$(stat -c %s "$f")" "$(sha256sum "$f" | cut -c1-16)"; done)
  echo
  echo "policy: compile with the SDP host tool, then ship it in the IFS (see pqgate.build):"
  echo "  secpolcompile -o secpol.bin etc/pqgate/pqgate.policy   # -> /proc/boot/secpol.bin"
  echo "on the QNX target (as root, after copying this tree to /):"
  echo "  secpolpush"
  echo "  sh /etc/pqgate/startup.sh"
  echo "  on -T updater_t   /bin/sh -c 'cat /tmp/updates/good.pqg > /dev/pqgate'      # accepted"
  echo "  on -T updater_t   /bin/sh -c 'cat /tmp/updates/tampered.pqg > /dev/pqgate'  # rejected"
  echo "  on -T untrusted_t /bin/sh -c 'cat /tmp/updates/good-v2.pqg > /dev/pqgate'   # denied by secpol"
  echo "or merge pqgate.build into an IFS buildfile and run mkifs."
} > "$STAGE/MANIFEST.txt"

echo
cat "$STAGE/MANIFEST.txt"
echo
echo "qnx-stage: OK -> $STAGE"
