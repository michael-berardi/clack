---
name: clack
description: Write, build, test, and formally contract-verify Clack (.cl / .rt / .rs-dialect) programs with zero target/ bloat and structured agent diagnostics.
---

# Clack Language Skill

Clack evolves Anthropic's Rattle into a fast, cross-platform (macOS ARM64/x86_64,
Linux x86_64/ARM64, Windows x86_64/ARM64), batteries-included systems language
designed for AI coding agents and evidence-based engineering.

## Commands

```bash
clack new myapp                  # scaffold project (clack.toml + src/main.cl)
clack check --json .             # sub-50ms type + borrow + contract check with machine-applicable fixes
clack build [--release] .        # compile native binary via global content-addressed cache (~/.cache/clack/cas)
clack run . -- arg1 arg2         # build + execute
clack test [--json] .            # run all #[test] functions
clack verify --strict --emit-evidence out.clack-evidence.json .
clack verify --emit-antt antt_out/ .   # export MIR contracts to AnTT proof skeletons
clack fmt [--check] src/main.cl  # canonical deterministic formatter
clack doctor --json              # verify toolchain, targets, cache footprint
clack cache stats | gc           # inspect or prune global CAS
clack migrate path/to/file.rs    # Rust/Rattle migration analyzer
```

## Syntax & Idioms

- **Primitives**: `bool`, `i8`, `i16`, `i32`, `i64`, `isize`, `u8`, `u16`, `u32`, `u64`, `usize`, `f32`, `f64`, `char`, `()`
- **Core types**: `String`, `Vec<T>`, `Map<String, V>`, `Option<T>`, `Result<T, E>`, `Json`
- **Contracts** (inline — no separate `specs/` or Bazel required):
  ```clack
  #[total]
  pub fn clamp(x: i64, lo: i64, hi: i64) -> i64
      requires { lo <= hi }
      ensures { result >= lo && result <= hi }
  {
      if x < lo { lo } else if x > hi { hi } else { x }
  }
  ```
- **Effects**: `#[total]`, `#[never_panics]`, `#[pure]`, `#[unconfined]`
- **Linearity**: `#[linear]` structs MUST be consumed exactly once on every path (`CL4001`/`CL4002`). Normal structs are affine (`Drop`) by default unless `#![strict_linear]` is active.
- **Path-sensitive borrows**: Returning a borrow in one branch of `if`/`match` does not block borrowing in sibling branches.
- **Contract safety rules**:
  - Never bind a pattern variable with the same name as a `const` (`CL5001`).
  - Never reference `.new` inside `requires { ... }` (`CL5002`).
  - Every `extern "C"` declaration must carry `#[axiom]` (`CL5003`).
- **Batteries-included stdlib** (compiled once in global CAS):
  - `std::io`, `std::fs`, `std::path`, `std::env`, `std::process`
  - `std::json` (RFC 8259 parser + RFC 8785 canonical sorted-key serializer)
  - `std::crypto::sha256` (FIPS 180-4)
  - `std::encoding::{hex, base64}`, `std::time`, `std::math`, `std::regex`, `std::unicode`
