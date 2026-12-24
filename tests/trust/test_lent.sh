#!/usr/bin/env bash
# References handed on in every way while their owner ends or changes, compared with rustc and run under the address sanitizer (gen_lent.py):
# a part of them here, `gen_lent.py build/clack --full` for all.
set -euo pipefail
cd "$(dirname "$0")/../.."
exec python3 tests/trust/gen_lent.py "${CLACK:-build/clack}" --count 160 --seed 3
