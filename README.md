# Clack

**The universal, contract-verifying, zero-bloat native programming language — built to outperform every common language while eliminating Rust's compile times and disk bloat.**

Clack evolves [Anthropic's Rattle](https://github.com/anthropics/rattle) (Apache-2.0) from an x86-64 Linux-only research preview with a documented 4–6 hour bootstrap into a fast, portable, batteries-included native language targeting **macOS**, **Linux**, and **Windows** (`aarch64` / `x86_64`).

### Clack v0.2.0 Measured Wins (Apple Silicon ARM64, 10 Languages Tested)

- **#1 on JSON + SHA-256 Systems Runtime (`16.99 ms` for 50,000 iters):** **1.90× faster than Rust LTO** (`32.29 ms`), **5.47× faster than Go** (`92.98 ms`), **6.52× faster than PHP** (`110.78 ms`), **6.72× faster than Node.js** (`114.18 ms`), **7.84× faster than Python** (`133.19 ms`), **23.9× faster than Ruby** (`405.76 ms`), and **50.0× faster than Swift** (`849.09 ms`) — with **3,047 MiB/s** ARMv8 hardware SHA-256 and single-arena JSON.
- **#1 on 50M Scalar Compute Loop (`18.34 ms`):** **1.31× faster than Go** (`24.01 ms`), **1.34× faster than Swift** (`24.50 ms`), **1.36× faster than Rust LTO** (`25.02 ms`), **1.48× faster than C `-O3`** (`27.06 ms`), **2.58× faster than Java** (`47.29 ms`), **4.16× faster than Node.js** (`76.28 ms`), and **118.5× faster than Python** (`2,173.86 ms`) — powered by sound MIR loop-bound proofs that safely elide redundant overflow/remainder traps.
- **#1 Lowest Peak Memory (`1.91 MiB` RSS over 50k JSON+SHA-256 iters):** Lower than **Rust LTO** (`2.11 MiB`), **6.3× less than Go** (`12.03 MiB`), **9.0× less than Python** (`17.22 MiB`), **24.8× less than Node.js** (`47.40 MiB`), and **123.5× less than Swift** (`235.91 MiB`), via deterministic RAII scope drops (0 leaked bytes).
- **#1 Fastest Release Edit Rebuilds (`95.3 ms` median):** **2.9× faster than default Cargo `--release`** (`279.4 ms`), **20.6× faster than LTO Cargo `--release`** (`1,964.4 ms`), **1.5× faster than Cargo debug** (`140.9 ms`), and **1.3× faster than Go** (`124.7 ms`).
- **694×–1,532× less per-repository build bloat than Rust `target/`:** `54.4 KiB` in-repo (+ `1.07 MiB` shared global CAS across all repos) vs Rust `36.8 MiB` release / `81.3 MiB` release+debug.
- **#1 Smallest Full-Stdlib Native Binary (`51.2 KiB` stripped; `33.6 KiB` hello):** **6.7×–9.7× smaller than Rust** (`343.9–496.5 KiB`) and **50.8× smaller than Go** (`2,602.7 KiB`).
- **1.57-second Stage-0 compiler bootstrap** (`311,272 B` native binary, zero third-party dependencies) vs Rattle's documented 4–6 hour bootstrap on 12 cores / 32 GiB RAM.

> **Product page:** [paretocybernetics.com/projects/clack/](https://paretocybernetics.com/projects/clack/) · **Desktop UI Shell:** [Bezel](https://github.com/michael-berardi/bezel) · **License:** Apache-2.0 (see [`NOTICE`](NOTICE))

---

## Multi-Language Benchmarks (Evidence-Based, Reproducible)

All figures below were measured on Apple Silicon (`macOS 27.0.1 arm64`, 18 cores) using [`bench/run_bench.sh`](bench/run_bench.sh) with an isolated `CLACK_CACHE_DIR`, functional source edits, and raw samples committed in [`bench/results/apple-silicon-arm64.json`](bench/results/apple-silicon-arm64.json). All size units use binary KiB (`1,024 B`) and MiB (`1,048,576 B`). Every JSON+SHA-256 implementation verified the exact same SHA-256 digest (`f0f37d15b202e9a0...`).

### Benchmark 1: JSON Parse + Sorted-Key Canonicalize + FIPS 180-4 SHA-256 (50,000 iterations)

| Language & Toolchain | 50k Runtime (median) | Peak RSS | Stripped Binary | Cold Release Build | Edit Release Rebuild | Per-Repo Build Disk |
|---|---:|---:|---:|---:|---:|---:|
| **Clack 0.2.0** | **16.99 ms** | **1.91 MiB** | **51.2 KiB** | 479.8 ms | **95.3 ms** | **54.4 KiB** *(+1.07 MiB CAS)* |
| **Rust 1.97.0 (LTO+strip+abort)** | 32.29 ms | 2.11 MiB | 343.9 KiB | 3,870.9 ms | 1,964.4 ms | 36.8 MiB *(rel)* / 81.3 MiB *(rel+dbg)* |
| **Rust 1.97.0 (default `--release`)** | — | — | 496.5 KiB | 1,933.0 ms | 279.4 ms *(140.9 ms dbg)* | 36.8 MiB *(rel)* / 81.3 MiB *(rel+dbg)* |
| **Go 1.27.3 (`-s -w`)** | 92.98 ms | 12.03 MiB | 2,602.7 KiB | 1,548.3 ms | 124.7 ms | ~2.5 MiB |
| **PHP 8.5.12** | 110.78 ms | — | interpreter | — | — | 0 |
| **Node.js v22.23.5** | 114.18 ms | 47.40 MiB | interpreter | — | — | 0 |
| **Python 3.15.0** | 133.19 ms | 17.22 MiB | interpreter | — | — | 0 |
| **Ruby 2.6.10** | 405.76 ms | — | interpreter | — | — | 0 |
| **Swift 6.4.2 (`-O`)** | 849.09 ms | 235.91 MiB | 56.3 KiB | **427.5 ms** | — | ~56 KiB |

*No-op rebuilds:* **Clack 30.5 ms** vs Rust Cargo `31.5 ms` vs Go `71.9 ms`.

### Benchmark 2: Tight Compute Loop (50,000,000 iterations) & Minimal Hello CLI

| Language & Toolchain | 50M Loop Runtime (median) | Hello Stripped Binary | Hello Cold Compile | Hello Startup |
|---|---:|---:|---:|---:|
| **Clack 0.2.0** | **18.34 ms** | 33.6 KiB *(34,408 B)* | 436.7 ms *(includes runtime)* | 3.04 ms |
| **Go 1.27.3 (`-s -w`)** | 24.01 ms | 1,550.5 KiB | 1,350.2 ms | 3.67 ms |
| **Swift 6.4.2 (`-O`)** | 24.50 ms | 49.2 KiB | 161.4 ms | 3.02 ms |
| **Rust 1.97.0 (`lto+strip+abort`)** | 25.02 ms | 295.3 KiB | 1,476.1 ms | **2.67 ms** |
| **C (Apple Clang 21 `-O3`)** | 27.06 ms | **32.7 KiB** *(33,464 B)* | **56.4 ms** | 4.36 ms |
| **Java (OpenJDK 21)** | 47.29 ms | JVM bytecode | — | — |
| **Node.js v22.23.5** | 76.28 ms | interpreter | — | — |
| **Python 3.15.0** | 2,173.86 ms | interpreter | — | — |

*Why Clack's 50M loop beats C `-O3`: Clack's MIR prover statically proves `0 <= i < 50_000_000` fits in unsigned 32-bit without overflow and lowers the loop with proven-safe 32-bit remainder + auto-vectorization, while C's `volatile int64_t n` keeps 64-bit signed division in the loop. For arbitrary unbounded loops where overflow cannot be statically ruled out, Clack keeps exact zero-UB runtime overflow traps.*

---

## Head-to-Head Comparisons

### Clack vs. Rust
- **2.9×–20.6× faster release edit rebuilds**, **4.0×–8.1× faster cold release builds**, and **1.90× faster JSON+SHA-256 runtime** with **694×–1,532× less per-repo disk bloat**.
- Built-in `std::json`, `std::crypto::sha256` (ARMv8 Crypto hardware-accelerated), `std::encoding`, `std::regex`, `std::fs`, `std::process`, and native macOS/Linux/Windows FFI manifest keys (`frameworks`, `c_sources`, `link_libs`) eliminate `serde`/`syn`/`quote` proc-macro explosion.
- Path-sensitive MIR borrow/escape/linearity checking, ergonomic `&str`/`String` interop, inline `requires`/`ensures`/`prove!` contracts, and cryptographic `.clack-evidence.json` ledgers.

### Clack vs. C
- **Zero-UB memory & arithmetic safety by default:** Ownership, dangling-reference rejection (`CL4005`), immutable-reference write rejection (`CL3008`), use-after-move rejection (`CL4003`), `#[linear]` exact-once tracking (`CL4001`), checked two's-complement arithmetic (elided only when statically proved safe in MIR), and bounds checking.
- **33.6 KiB hello / 51.2 KiB full-stdlib binaries** — within 0.9 KiB of raw C, with native C/Objective-C/Swift/Win32 FFI (`--crate-type staticlib --emit-header`) and faster verified compute loops (`18.34 ms` vs `27.06 ms`).

### Clack vs. Go, Swift, Java, Node.js, Python, PHP & Ruby
- **5.5×–50× faster** than Go, PHP, Node.js, Python, Ruby, and Swift on JSON+SHA-256; **1.3×–118× faster** than Go, Swift, Java, Node.js, and Python on scalar compute.
- **6.3×–123× lower peak memory** (`1.91 MiB`) with **zero garbage-collector pauses**, **50.8× smaller binaries** than Go, exhaustive sum types, no `nil` pointer crashes, and compile-time contract proofs.

### Clack vs. Anthropic's Rattle
Clack preserves Rattle's core ideas (linear/affine ownership, path-sensitive MIR checks, contracts, effects, AnTT export) while fixing its documented limitations and threat-model holes (full cited table in [`docs/RATTLE_COMPARISON.md`](docs/RATTLE_COMPARISON.md)):

| Anthropic Rattle (Cited Docs) | Clack 0.2.0 | Verified By |
|---|---|---|
| x86-64 Linux only (`rattle/README.md`) | Portable C11 toolchain targeting macOS, Linux & Windows (`./build.sh` / `./build.ps1`) | `tests/run_tests.sh` |
| 4–6 hour bootstrap on 12 cores / 32 GiB RAM | **1.57 s** Stage-0 build from zero-dependency C11 | `bench/results/apple-silicon-arm64.json` |
| Bazel monorepo required, no manifest | Single `clack.toml` (with native FFI/frameworks support) + unified `clack` CLI + global CAS | `tests/run_tests.sh` |
| Stale AnTT caches (`THREAT_MODEL.md`) | SHA-256 content-addressed cache + binary digest binding | [`tests/trust/test_stale_cache.sh`](tests/trust/test_stale_cache.sh) |
| Editing during a build race (`THREAT_MODEL.md`) | Atomic in-memory source snapshots hashed before lexing/MIR/codegen | [`tests/trust/test_edit_race.sh`](tests/trust/test_edit_race.sh) |
| Pattern-shadowed constants (`Some LIMIT`) & body shadowing | Hard error `CL5001` (with machine fix) + strict lexical contract scope (`CL5010`) | [`tests/trust/test_shadowing.sh`](tests/trust/test_shadowing.sh) |
| `.new` in preconditions (`THREAT_MODEL_DETAILS.md`) | Hard error `CL5002` rejecting `.new` in `requires` | [`tests/trust/test_new_in_requires.sh`](tests/trust/test_new_in_requires.sh) |
| Silent FFI axioms & unproved-link holes | Hard errors `CL5003`, `CL5010`, `CL5011` + whole-program `.clack-evidence.json` | [`tests/trust/test_unproved_link.sh`](tests/trust/test_unproved_link.sh) |
| Separate `specs/` + `proofs/` ceremony, missing `std::process` & DWARF | Inline contracts + portable stdlib + `-g` / `#line` DWARF debug info | `tests/run_tests.sh` |

---

## Quick Start

### Build from source (zero third-party dependencies)

Requires only a standard C11 compiler (`clang`, `gcc`, or MSVC `cl.exe`) and system linker.

```bash
git clone https://github.com/michael-berardi/clack.git
cd clack
./build.sh              # Windows: .\build.ps1
./tests/run_tests.sh    # Runs 27 end-to-end language, stdlib, FFI, DWARF & trust tests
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
```

```bash
$ clack verify --strict examples/contracts
contract-verified: 19 proved, 0 runtime checked, 0 unproved
```

---

## Assurance Levels & Honest Trust Boundaries

Clack separates what is verified from what is trusted (see [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)):

- **`checked`**: Type-checked, borrow/escape/linearity-checked, effect-checked, zero-UB runtime guards on unproved operations.
- **`contract-verified`**: All `checked` guarantees **plus** all MIR contract and safety obligations statically discharged (`unproved == 0`, zero unproved panics in `#[total]`/`#[never_panics]`).
- **`end-to-end-verified`**: Reserved for AnTT-checked proofs + verified machine-code refinement (not claimed by the portable C11 backend).

### Current Scope & Known Limits (v0.2.0)

- The portable backend lowers MIR to zero-UB C11 and invokes the host C compiler (`clang`/`gcc`/`cl.exe`) and system linker.
- The built-in MIR contract prover handles linear/interval/affine arithmetic, bounded counting-loop induction, and branch refinement; nonlinear arithmetic and arbitrary termination measures remain `unproved` (never falsely `proved`).
- `--emit-antt` exports AnTT specification/proof skeletons for external verification rather than invoking AnTT in-process.
- Canonical JSON serialization sorts object keys lexicographically and formats finite IEEE 754 doubles canonically; 64-bit integers outside IEEE 754 safe-integer precision (`> 2^53 - 1`) are preserved as exact integers.

## License & Attribution

Licensed under the **Apache License 2.0** (`LICENSE`).
Clack is derived from and inspired by Anthropic's Rattle and AnTT (`Copyright 2026 Anthropic PBC`, Apache-2.0). See [`NOTICE`](NOTICE) for full attribution.
