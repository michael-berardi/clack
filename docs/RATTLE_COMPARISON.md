# How Clack Improves on Anthropic's Rattle

Clack is derived from and inspired by Anthropic's Rattle (`anthropics/rattle`,
Apache-2.0). Rattle proved that Rust-like ownership, path-sensitive borrow
checking, MIR-centered contracts, and fast incremental compilation can coexist.
However, Rattle's own documentation (`README.md`, `rattle/docs/GUIDE.md`,
`rattle/docs/THREAT_MODEL.md`, `rattle/docs/THREAT_MODEL_DETAILS.md`) documents
major practical limitations and soundness holes. Clack addresses each one directly:

| Rattle Limitation / Threat-Model Hole (Cited) | Clack Fix | Regression Test |
|---|---|---|
| **x86-64 Linux only** (`rattle/README.md`: "Rattle only supports x86-64 Linux") | Native support for macOS (ARM64/x86_64), Linux (x86_64/ARM64), and Windows (x86_64/ARM64) | `./tests/run_tests.sh` + `./build.sh` / `./build.ps1` |
| **4–6 hour bootstrap on 12 cores / 32 GiB RAM** (`rattle/README.md`: "takes four to six hours") | Zero-dependency portable C11 Stage-0 compiler builds in **<2 seconds** with `./build.sh` / `./build.ps1` | `./build.sh` timed build |
| **Bazel monorepo lock-in, no package manager** (`rattle/docs/GUIDE.md`: "What is missing") | Single `clack.toml` manifest + unified `clack` CLI + global content-addressed cache (`~/.cache/clack/cas/`) | `clack new/build/test` |
| **Stale AnTT caches accepting false proofs** (`rattle/docs/THREAT_MODEL.md`: "Stale AnTT caches") | Content-addressed cache keyed by SHA-256 of atomic source snapshots + compiler hash + target + CC version + verification mode | `tests/trust/test_stale_cache.sh` |
| **Editing during a build race** (`rattle/docs/THREAT_MODEL.md`: "Editing during a build") | Compiler reads every source file atomically into memory once and hashes those exact bytes for lexing, MIR, verification, and evidence | `tests/trust/test_edit_race.sh` |
| **Pattern-shadowed constants in contracts/matches** (`rattle/docs/THREAT_MODEL.md`: "Misleading contracts — `Some LIMIT` binds a new variable") | Hard compile error `CL5001` with machine-applicable fix whenever a pattern identifier shadows an in-scope `const` | `tests/trust/test_shadowing.sh` |
| **`.new` in preconditions making contracts vacuously empty** (`rattle/docs/THREAT_MODEL_DETAILS.md`) | Hard compile error `CL5002` rejecting `.new` inside any `requires { ... }` clause | `tests/trust/test_new_in_requires.sh` |
| **Silent FFI axioms & unlinked unproved libraries** (`rattle/docs/THREAT_MODEL.md`: "With foreign code", "Unlinked libraries") | Hard compile error `CL5003` for any `extern "C"` without explicit `#[axiom]`; whole-program `.clack-evidence.json` binds every module, axiom, and final binary SHA-256 | `tests/trust/test_unproved_link.sh` |
| **Heavy separate `specs/` + `proofs/` + `lemmas/` ceremony** (`rattle/docs/GUIDE.md`) | Inline `requires`/`ensures`/`invariant`/`prove!` discharged automatically by the built-in MIR interval+relational prover, plus `--emit-antt` for full AnTT export | `examples/contracts/` |
| **Missing stdlib (`std::process`, JSON, SHA-256, cross-platform FS) & missing DWARF debug info** (`rattle/docs/GUIDE.md`: "What is missing") | Batteries-included portable stdlib (`fs`, `process`, `json` RFC 8259+8785, `sha256`, `base64`, `hex`, `regex`, `math`, `time`, `unicode`) + `#line` DWARF debug info + `--emit-header` C-FFI | `tests/run_tests.sh` |
