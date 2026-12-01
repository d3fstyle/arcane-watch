#!/usr/bin/env bash
# Wrapper so PlatformIO works fully from the project tree (no IDE).
set -euo pipefail
root="$(cd "$(dirname "$0")" && pwd)"
export PLATFORMIO_CORE_DIR="${PLATFORMIO_CORE_DIR:-$root/.platformio-home}"
export PATH="$root/.pio-venv/bin:$PATH"
if [[ ! -x "$root/.pio-venv/bin/pio" ]]; then
  cat >&2 <<'EOF'
Missing .pio-venv — bootstrap once:
  python3 -m venv .pio-venv
  .pio-venv/bin/pip install -U pip platformio
EOF
  exit 1
fi
exec pio "$@"
