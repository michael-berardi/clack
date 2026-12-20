# Contributing to Clack

1. Run `./build.sh` to build `build/clack`.
2. Run `./tests/run_tests.sh` — all language, borrow-checker, contract-prover,
   stdlib vector, and trust-boundary regression tests must pass.
3. Keep the Stage-0 compiler zero-dependency portable C11 so it builds cleanly
   on macOS (ARM64/x86_64), Linux (x86_64/ARM64), and Windows (x86_64/ARM64).
4. Never soften soundness checks: `unknown` must never report as `proved`.
