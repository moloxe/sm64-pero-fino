#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BIN="$ROOT/build/us_pc/sm64.us.f3dex2e"

if [[ ! -x "$BIN" ]]; then
    echo "Error: no existe $BIN. Ejecuta primero ./build.sh" >&2
    exit 1
fi

if [[ "${1:-}" == "debug" ]]; then
    shift
    exec /usr/bin/lldb -- "$BIN" --savepath '!' "$@"
fi

exec "$BIN" --savepath '!' "$@"
