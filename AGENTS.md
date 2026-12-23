# Working with Clack

Clack is a cross-platform (macOS, Linux, Windows), fast-compiling, memory-safe
systems language with inline contracts, path-sensitive ownership/borrow checking,
a global content-addressed build cache, and verifiable evidence bundles.

- Read `skills/clack/SKILL.md` before writing `.cl` programs.
- Build the Stage-0 compiler: `./build.sh` (macOS/Linux) or `./build.ps1` (Windows).
- Run full test & trust regression suite: `./tests/run_tests.sh`.
- Run benchmarks: `./bench/run_bench.sh`.
- Build release archives with `scripts/build-release.sh <folder>` only: it sets the oldest supported macOS, signs, and builds a program with what it packed.
- Soundness invariant: `unknown` obligations MUST NEVER be reported as `proved`.

- A measurement keeps the version it was made with. Measure again on the new release, or say in the text when it was made.
