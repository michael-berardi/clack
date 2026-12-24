#!/usr/bin/env bash
# What one arm of join! changes no other arm reads (gen_arms.py). A number was read as it had been before.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
command -v python3 > /dev/null || { echo "skip: needs python3"; exit 0; }
python3 "$root/tests/trust/gen_arms.py" "${CLACK:-${1:-$root/build/clack}}"
