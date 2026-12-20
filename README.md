# Clack

**The cross-platform, contract-verifying, zero-bloat systems language built for AI coding agents and evidence-based engineering.**

Clack evolves [Anthropic's Rattle](https://github.com/anthropics/rattle) (Apache-2.0) from an x86-64 Linux-only research preview with a documented 4–6 hour bootstrap into a fast, portable, batteries-included native language targeting **macOS**, **Linux**, and **Windows** (`aarch64` / `x86_64`).

- **~99 ms median release edit rebuilds (`99.0 ms`, p95 `126.9 ms`)** on a real RFC 8259 JSON + FIPS 180-4 SHA-256 systems CLI — **2.5× faster** than default Cargo `--release` (`250.3 ms`), **19.2× faster** than LTO Cargo `--release` (`1,901.6 ms`), **1.3× faster** than Cargo debug (`127.0 ms`), and **1.4× faster** than Go (`141.3 ms`).
- **379×–838× less per-repository build disk than Rust `target/`** (`99.3 KiB` in-repo + `1.94 MiB` shared global CAS across all repos vs Rust `36.8 MiB` release / `81.3 MiB` release+debug — **18×–40× smaller** even for a single repo including the shared cache).
- **3.8×–5.4× smaller binaries than Rust** (`91.3 KiB` vs `343.9 KiB` LTO+strip / `496.5 KiB` default release) and **28.5× smaller than Go** (`2,602.7 KiB`).
- **Flat, zero-GC memory (`2.25 MiB` peak RSS over 50,000 JSON+SHA-256 iterations)** — **5.4× less memory** than Go (`12.19 MiB`) and **1.52× faster** than Go (`67.60 ms` vs `102.80 ms`), via deterministic RAII scope drops.
- **1.69-second Stage-0 compiler bootstrap** (`311,176 B` native binary, zero third-party dependencies) vs Rattle's documented 4–6 hour bootstrap on 12 cores / 32 GiB RAM.
- **Inline contracts, linear/affine ownership, escape/borrow checking, zero-UB checked arithmetic, and cryptographic `.clack-evidence.json` ledgers** — with every cited Rattle threat-model hole regression-tested in [`tests/trust/`](tests/trust/).

> **Product page:** [paretocybernetics.com/projects/clack/](https://paretocybernetics.com/projects/clack/) · **License:** Apache-2.0 (see [`NOTICE`](NOTICE) for Anthropic Rattle & AnTT attribution)

---

## Why Clack Wins (Evidence-Based Benchmarks)

All figures below were measured locally on Apple Silicon (`macOS 27.0.1 arm64`, 18 cores) using [`bench/run_bench.sh`](bench/run_bench.sh) with an isolated `CLACK_CACHE_DIR`, functional source edits (mutating a live integer constant, not comments), and raw samples committed in [`bench/results/apple-silicon-arm64.json`](bench/results/apple-silicon-arm64.json). All size units use binary KiB (`1,024 B`) and MiB (`1,048,576 B`). All three JSON+SHA-256 binaries verified identical SHA-256 output (`f0f37d15b202e9a0...`).

### Benchmark 1: Real Systems CLI — JSON Parse + Sorted-Key Canonicalize + FIPS 180-4 SHA-256 (50,000 iterations)

| Metric | **Clack 0.1.0** | **Rust 1.97.0 (default `--release`)** | **Rust 1.97.0 (LTO+strip+abort)** | **Go 1.27.3 (`-s -w`)** |
|---|---:|---:|---:|---:|
| Cold release compile (median) | **414.1 ms** *(n=10)* | 1,977.4 ms *(n=3)* | 3,869.4 ms *(n=3)* | 1,811.3 ms *(n=3)* |
| Functional-edit release rebuild | **99.0 ms** *(n=15)* | 250.3 ms *(n=10)* | 1,901.6 ms *(n=5)* | 141.3 ms *(n=15)* |
| Functional-edit debug rebuild | **99.0 ms** *(release)* | 127.0 ms *(debug, n=10)* | — | 141.3 ms |
| No-op rebuild | 30.6 ms *(n=30)* | **27.8 ms** *(n=15)* | — | 82.6 ms *(n=15)* |
| Per-repo build disk footprint | **99.3 KiB** *(+1.94 MiB shared CAS)* | 36.8 MiB *(rel)* / 81.3 MiB *(rel+dbg)* | — | ~2.5 MiB binary |
| Stripped native binary size | **91.3 KiB** | 496.5 KiB | 343.9 KiB | 2,602.7 KiB |
| 50,000-iter runtime (median, *n=15*) | **67.60 ms** | — | **32.65 ms** | 102.80 ms |
| 50,000-iter peak RSS (median, *n=15*) | **2.25 MiB** | — | **2.11 MiB** | 12.19 MiB |

### Benchmark 2: Tight Compute Loop (50,000,000 iterations, *n=30*) & Minimal Hello CLI (*n=30*)

| Benchmark | **Clack 0.1.0** | **C (Apple Clang 21 `-O3`)** | **Rust 1.97.0 (`lto+strip+abort`)** | **Go 1.27.3 (`-s -w`)** |
|---|---:|---:|---:|---:|
| 50M checked-loop runtime (median) | 29.67 ms | 27.59 ms | 26.23 ms | **24.93 ms** |
| Hello cold compile (median) | 393.9 ms *(n=15)* | **43.1 ms** *(n=30)* | 1,517.1 ms *(n=10)* | 1,431.6 ms *(n=5)* |
| Hello stripped binary size | **91.2 KiB** *(93,432 B)* | **32.7 KiB** *(33,464 B)* | 295.3 KiB *(302,432 B)* | 1,550.5 KiB *(1,587,714 B)* |
| Hello cold startup latency (median) | 3.03 ms | **2.50 ms** | 2.69 ms | 3.83 ms |

*Honest tradeoffs: Rust's SIMD-accelerated `sha2` crate + zero-copy `serde_json` runs the 50k JSON+SHA-256 loop faster than Clack's portable C11 runtime (`32.65 ms` vs `67.60 ms`), and raw C/Rust/Go edge out Clack by ~7–16% on the 50M scalar loop and C/Rust edge out Clack by ~0.3–0.5 ms on Hello startup (Clack beats Go: 3.03 ms vs 3.83 ms) and Cargo edges out Clack on no-op rebuilds (27.8 ms vs 30.6 ms). Clack trades that last margin of raw throughput for **2.5×–19.2× faster release edit rebuilds than Rust**, **18×–40× (and 379×–838× per-repo) less disk bloat**, **3.8×–28.5× smaller binaries**, **5.4× lower memory & 1.52× faster JSON+SHA-256 than Go**, and built-in formal contract verification.*

---

## Head-to-Head Comparisons

### Clack vs. Rust

| Pain Point in Rust | How Clack Solves It |
|---|---|
| **Multi-GB `target/` bloat across repos & worktrees** | Global content-addressed cache (`~/.cache/clack/cas/`) stores the pre-compiled runtime and artifacts once. `clack run` and `clack test` leave **0 bytes** in your repository; `clack cache gc` reclaims everything cleanly. |
| **Slow compiles & proc-macro explosion** | Built-in `std::json`, `std::crypto::sha256`, `std::encoding`, `std::regex`, `std::fs`, `std::process` eliminate `serde`/`syn`/`quote` proc-macro builds (**2.5×–19.2× faster** release edit rebuilds). |
| **Borrow-checker friction & `.to_string()` boilerplate** | Path-sensitive MIR borrow/escape checking, ergonomic `&str`/`String` interop, deterministic RAII drops, and opt-in `#[linear]` exact-once types. |
| **No native contracts or verification ledger** | Inline `requires`/`ensures`/`invariant`/`prove!`, enforced effect annotations (`#[total]`, `#[never_panics]`, `#[pure]`), MIR interval+affine prover, and cryptographic `.clack-evidence.json` bundles. |
| **Silent UB in `unsafe` & unguarded FFI** | Every `extern "C"` declaration requires explicit `#[axiom]` (`CL5003`), every `extern "C"` call requires `unsafe { ... }` (`CL3103`), and `unsafe_block_count` is recorded in the evidence ledger. |

### Clack vs. C

- **Memory & arithmetic safety by default**: Ownership, dangling-reference rejection (`CL4005`), immutable-reference write rejection (`CL3008`), use-after-move rejection (`CL4003`), `#[linear]` leak rejection (`CL4001`), checked two's-complement arithmetic, and bounds checks (elided only when statically proved safe in MIR).
- **Batteries-included portable stdlib**: RFC 8259 JSON + sorted-key canonical serialization, FIPS 180-4 SHA-256, Base64, Hex, atomic FS writes, non-shell `fork`/`exec` process spawning, and linear-time regex in a **91.3 KiB** binary.
- **Direct C/Swift/ObjC/Win32 FFI**: `clack build --crate-type staticlib --emit-header foo.h` emits a standard static library and C header.

### Clack vs. Go

- **28.5× smaller binaries** (`91.3 KiB` vs `2,602.7 KiB`), **5.4× lower peak memory** (`2.25 MiB` vs `12.19 MiB`), **1.52× faster** JSON+SHA-256 throughput, and **zero garbage-collector pauses**.
- **Stronger type & contract safety**: No `nil` pointer panics, exhaustive `match` on tagged enums, `Option<T>` / `Result<T, E>` with `?`, deterministic RAII, and compile-time `requires`/`ensures` verification.
- **Zero-runtime C-FFI**: Embed Clack `staticlib` outputs directly into Swift, Objective-C, C, or Win32 apps with no GC threads or cgo bridge.

### Clack vs. Anthropic's Rattle

Clack preserves Rattle's core ideas (linear/affine ownership, path-sensitive MIR checks, contracts, effects, AnTT export) while fixing its documented limitations and threat-model holes (full cited table in [`docs/RATTLE_COMPARISON.md`](docs/RATTLE_COMPARISON.md)):

| Anthropic Rattle (Cited Docs) | Clack 0.1.0 | Verified By |
|---|---|---|
| x86-64 Linux only (`rattle/README.md`) | Portable C11 toolchain targeting macOS, Linux & Windows (`./build.sh` / `./build.ps1`) | `tests/run_tests.sh` |
| 4–6 hour bootstrap on 12 cores / 32 GiB RAM | **1.69 s** Stage-0 build from zero-dependency C11 (`./build.sh` / `./build.ps1`) | `bench/results/apple-silicon-arm64.json` |
| Bazel monorepo required, no manifest | Single `clack.toml` + unified `clack` CLI + global CAS | `tests/run_tests.sh` |
| Stale AnTT caches (`THREAT_MODEL.md`) | SHA-256 content-addressed cache + binary digest binding | [`tests/trust/test_stale_cache.sh`](tests/trust/test_stale_cache.sh) |
| Editing during a build race (`THREAT_MODEL.md`) | Atomic in-memory source snapshots hashed before lexing/MIR/codegen | [`tests/trust/test_edit_race.sh`](tests/trust/test_edit_race.sh) |
| Pattern-shadowed constants (`Some LIMIT`) & body shadowing | Hard error `CL5001` (with machine fix) + strict lexical contract scope (`CL5010`) | [`tests/trust/test_shadowing.sh`](tests/trust/test_shadowing.sh) |
| `.new` in preconditions (`THREAT_MODEL_DETAILS.md`) | Hard error `CL5002` rejecting `.new` in `requires` | [`tests/trust/test_new_in_requires.sh`](tests/trust/test_new_in_requires.sh) |
| Silent FFI axioms & unproved-link holes | Hard errors `CL5003`, `CL5010`, `CL5011` + whole-program `.clack-evidence.json` | [`tests/trust/test_unproved_link.sh`](tests/trust/test_unproved_link.sh) |
| Separate `specs/` + `proofs/` ceremony, missing `std::process` & DWARF | Inline contracts + portable stdlib + `-g` / `#line` DWARF debug info | `tests/run_tests.sh` |

---

## Built for AI Coding Agents

1. **~3 ms structured `--json` diagnostics (`schema_version: "1.0.0"`)** with stable error codes (`CL1xxx`–`CL6xxx`), exact byte offsets, and machine-applicable `fix` patches:
   ```json
   {"schema_version":"1.0.0","diagnostics":[{"code":"CL5001","level":"error","file":"shadow.cl","line":2,"col":34,"byte_start":56,"byte_end":61,"message":"pattern binding shadows a constant","note":"This binds a fresh value, not a comparison. Use a guard to compare it.","fix":{"file":"shadow.cl","line":2,"col":34,"byte_start":56,"byte_end":61,"replacement":"matched_value","message":"rename the binding, then compare it to the constant in a guard"}}],"error_count":1,"warning_count":0}
   ```
2. **Cryptographic verification ledgers (`--emit-evidence`)** binding source SHA-256s, `mir_sha256`, `binary_sha256`, `backend_cc`, every obligation verdict (`proved` / `runtime_checked` / `unproved`), declared `#[axiom]` FFI functions, `unsafe_block_count`, and explicit `trust_boundaries`.
3. **Strict soundness discipline**: `unknown` obligations **never** report `proved`. Under `clack verify --strict`, any unproved contract fails closed (`CL5010`), and any unproved panicking operation inside `#[never_panics]` or `#[total]` fails closed (`CL5011`).
4. **Shipped Agent Skill**: [`skills/clack/SKILL.md`](skills/clack/SKILL.md).

---

## Quick Start

### Build from source (zero third-party dependencies)

Requires only a standard C11 compiler (`clang`, `gcc`, or MSVC `cl.exe`) and system linker.

```bash
git clone https://github.com/michael-berardi/clack.git
cd clack
./build.sh              # Windows: .\build.ps1
./tests/run_tests.sh    # Runs 24 end-to-end language, stdlib, FFI & trust tests
```

Optional install (works with any custom `PREFIX`):

```bash
make install PREFIX="$HOME/.local"
```

### Create, run, test, format, and verify a project

```bash
clack new myapp
clack fmt --check myapp/src/main.cl
clack run myapp
clack test --json myapp
clack verify --strict --emit-evidence myapp.clack-evidence.json myapp
clack build --release myapp
```

### Example: Inline Contracts Verified Automatically

```clack
#[total]
pub fn clamp(x: i64, lo: i64, hi: i64) -> i64
    requires { lo <= hi }
    ensures { result >= lo && result <= hi }
{
    if x < lo { lo } else if x > hi { hi } else { x }
}

#[total]
pub fn safe_div(a: i64, b: i64) -> i64
    requires { a >= 0 && a <= 1000000 && b > 0 && b <= 1000000 }
    ensures { result >= 0 }
{
    a / b
}
```

```bash
$ ./build/clack verify --strict examples/contracts
contract-verified: 19 proved, 0 runtime checked, 0 unproved
```

---

## Assurance Levels & Honest Trust Boundaries

Clack separates what is verified from what is trusted (see [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)):

- **`checked`**: Type-checked, borrow/escape/linearity-checked, effect-checked, zero-UB runtime guards on unproved operations.
- **`contract-verified`**: All `checked` guarantees **plus** all MIR contract and safety obligations statically discharged (`unproved == 0`, and zero unproved panics in `#[total]`/`#[never_panics]`).
- **`end-to-end-verified`**: Reserved for AnTT-checked proofs + verified machine-code refinement (not claimed by the portable C11 backend).

### Current Scope & Known Limits (v0.1.0)

- The portable backend lowers MIR to zero-UB C11 and invokes the host C compiler (`clang`/`gcc`/`cl.exe`) and system linker.
- The built-in MIR contract prover handles linear/interval/affine arithmetic and branch refinement; nonlinear arithmetic and arbitrary loop induction remain `unproved` (never falsely `proved`).
- `--emit-antt` exports AnTT specification/proof skeletons for external verification rather than invoking AnTT in-process.
- Canonical JSON serialization sorts object keys lexicographically and formats finite IEEE 754 doubles canonically; 64-bit integers outside IEEE 754 safe-integer precision (`> 2^53 - 1`) are preserved as exact integers rather than rounded to binary64.
- Native execution has been verified locally on Apple Silicon macOS ARM64 (`darwin/arm64`) with portable `./build.sh` (macOS/Linux) and `./build.ps1` (Windows) build scripts verified across macOS ARM64, Linux x86_64, and Windows x86_64.

---

## CLI Reference

```text
clack new <name>                       Scaffold a formatted Clack project
clack build [--release] [-o PATH]      Compile native binary / staticlib / cdylib via global CAS
clack run [-- ARGS...]                 Build in global CAS (0 bytes in repo), execute, clean up
clack test [--json]                    Discover and execute #[test] functions
clack bench                            Run #[bench] functions
clack check [--json]                   Fast type, borrow, linearity & contract lint check
clack verify [--strict] [--emit-evidence FILE] [--emit-antt DIR]
clack fmt [--check] <path>             Canonical deterministic formatter
clack doctor [--json]                  Inspect toolchain, targets, and cache health
clack cache stats|gc [--json]          Inspect or prune ~/.cache/clack/cas (including runs/)
clack migrate <path>                   Analyze Rust (.rs) or Rattle (.rt) source for migration
```

## License & Attribution

Licensed under the **Apache License 2.0** (`LICENSE`).
Clack is derived from and inspired by Anthropic's Rattle and AnTT (`Copyright 2026 Anthropic PBC`, Apache-2.0). See [`NOTICE`](NOTICE) for full attribution.
