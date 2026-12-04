#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PREFIX="$ROOT/.local-tools"

if [[ ! -x "$PREFIX/bin/gmake" ]]; then
    echo "Error: falta el toolchain local en $PREFIX." >&2
    exit 1
fi

export PATH="$PREFIX/bin:/usr/bin:/bin:/usr/sbin:/sbin:/opt/homebrew/bin"
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig"

MAKE_ARGS=(
    "-j$(sysctl -n hw.ncpu)"
    "CC=/usr/bin/clang"
    "CXX=/usr/bin/clang++"
    "CPP=/usr/bin/clang -E -P -x c -Wno-trigraphs"
    "PLATFORM_CFLAGS=-I$PREFIX/include"
    "PLATFORM_LDFLAGS=-L$PREFIX/lib -Wl,-rpath,$PREFIX/lib"
    "PYTHON=/usr/bin/python3"
)

if [[ "${1:-}" == "debug" ]]; then
    shift
    MAKE_ARGS+=("DEBUG=1")
fi

cd "$ROOT"
if [[ "${1:-}" != "clean" && "${1:-}" != "distclean" && ! -f "$ROOT/baserom.us.z64" ]]; then
    echo "Error: falta $ROOT/baserom.us.z64 para extraer los assets." >&2
    exit 1
fi

exec gmake "${MAKE_ARGS[@]}" "$@"
