#!/usr/bin/env bash
# Syntax-check the QNX resource-manager path with host gcc and the
# stub headers in tests/qnx_stubs. This is not a qcc / SDP build.
set -euo pipefail
ROOT="${1:-$(cd "$(dirname "$0")/.." && pwd)}"
CC="${CC:-gcc}"
exec "$CC" -fsyntax-only -std=gnu99 -D__QNX__ -D_QNX_SOURCE \
  -Wall -Wextra -Wpedantic \
  -I"$ROOT/tests/qnx_stubs" \
  -I"$ROOT/include" \
  -I"$ROOT/src" \
  -I"$ROOT/src/crypto" \
  "$ROOT/src/pqgate/resmgr.c"
