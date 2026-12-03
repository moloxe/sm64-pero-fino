#!/bin/sh
set -eu

ROOT="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"

MODE=""
LEVEL_NAME=""
REBUILD=0
NO_BUILD=0
DEBUG_MODE=0
REGEN_MAP=0
PASS_ARGS=""

print_usage() {
    cat <<'EOF'
Usage: sh ./dev.sh [OPTIONS] [-- EXTRA_GAME_ARGS...]

Developer launcher for sm64ex. Builds incrementally (if needed) and boots
directly into a target level with dev-friendly respawn behavior.

Options:
  --sandbox         Boot directly into the 100m x 200m developer sandbox
  --level <name>    Boot directly into any level folder (e.g. bob, castle_grounds)
  --regen-map       Regenerate levels/sandbox/areas/1/{model,collision}.inc.c
  --rebuild         Run a clean build before launching
  --no-build        Skip ./build.sh and run the existing binary
  --debug           Build with DEBUG=1 and launch under lldb
  --help            Show this help message
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --sandbox)
            MODE="sandbox"
            shift
            ;;
        --level)
            if [ "$#" -lt 2 ]; then
                echo "Error: --level requires a level folder name." >&2
                exit 1
            fi
            MODE="level"
            LEVEL_NAME="$2"
            shift 2
            ;;
        --regen-map)
            REGEN_MAP=1
            shift
            ;;
        --rebuild)
            REBUILD=1
            shift
            ;;
        --no-build)
            NO_BUILD=1
            shift
            ;;
        --debug)
            DEBUG_MODE=1
            shift
            ;;
        --help|-h)
            print_usage
            exit 0
            ;;
        --)
            shift
            break
            ;;
        *)
            PASS_ARGS="$PASS_ARGS $1"
            shift
            ;;
    esac
done

if [ "$#" -gt 0 ]; then
    for arg in "$@"; do
        PASS_ARGS="$PASS_ARGS $arg"
    done
fi

if [ -z "$MODE" ]; then
    echo "Error: specify a target mode (e.g. sh ./dev.sh --sandbox or --level <name>)." >&2
    print_usage >&2
    exit 1
fi

if [ "$REGEN_MAP" -eq 1 ]; then
    /usr/bin/python3 "$ROOT/levels/sandbox/map_spec.py"
fi

if [ "$NO_BUILD" -eq 0 ]; then
    if [ "$REBUILD" -eq 1 ]; then
        "$ROOT/build.sh" clean
    fi
    if [ "$DEBUG_MODE" -eq 1 ]; then
        "$ROOT/build.sh" debug
    else
        "$ROOT/build.sh"
    fi
fi

if [ "$MODE" = "sandbox" ]; then
    set -- --sandbox
else
    set -- --level "$LEVEL_NAME" --dev-respawn
fi

if [ "$DEBUG_MODE" -eq 1 ]; then
    # shellcheck disable=SC2086
    exec "$ROOT/run.sh" debug "$@" $PASS_ARGS
else
    # shellcheck disable=SC2086
    exec "$ROOT/run.sh" "$@" $PASS_ARGS
fi
