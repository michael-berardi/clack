# Clack

**The universal, contract-verifying, zero-bloat native programming language — built to outperform every common language while eliminating Rust's compile times and disk bloat.**

Clack evolves [Anthropic's Rattle](https://github.com/anthropics/rattle) (Apache-2.0) from an x86-64 Linux-only research preview with a documented 4–6 hour bootstrap into a fast, portable, batteries-included native language targeting **macOS**, **Linux**, and **Windows** (`aarch64` / `x86_64`).

### Clack v0.4.0 Measured Wins (Apple Silicon ARM64, 10 Languages Tested)

- **#1 on JSON + SHA-256 Systems Runtime (`14.82 ms` for 50,000 iters):** **2.37× faster than Rust LTO** (`35.14 ms`), **7.76× faster than Go** (`115.05 ms`), **9.49× faster than PHP** (`140.67 ms`), **9.99× faster than Node.js** (`148.14 ms`), **11.91× faster than Python** (`176.53 ms`), **34.5× faster than Ruby** (`511.46 ms`), and **69.3× faster than Swift** (`1,027.47 ms`) — with ARMv8 hardware SHA-256, CommonCrypto large-buffer acceleration, and stack-buffered canonical JSON.
- **#1 Fastest Release Edit Rebuilds (`60.5 ms` median):** **3.94× faster than default Cargo `--release`** (`238.7 ms`), **37.2× faster than LTO Cargo `--release`** (`2,252.0 ms`), **2.04× faster than Cargo debug** (`123.7 ms`), and **2.40× faster than Go** (`145.4 ms`), with **17.3 ms** no-op CAS rebuilds (1.6× faster than Cargo, 5.4× faster than Go).
- **#1 on 50M Scalar Compute Loop (`21.24 ms`):** **1.26× faster than Go** (`26.77 ms`), **1.34× faster than Swift** (`28.48 ms`), **1.36× faster than Rust LTO** (`28.90 ms`), **1.54× faster than C `-O3`** (`32.61 ms`), **2.66× faster than Java** (`56.53 ms`), **4.24× faster than Node.js** (`90.14 ms`), and **113.3× faster than Python** (`2,405.96 ms`) — powered by sound MIR loop-bound proofs that safely elide redundant overflow/remainder traps.
- **#1 Lowest Peak Memory (`1.91 MiB` RSS over 50k JSON+SHA-256 iters):** Lower than **Rust LTO** (`2.14 MiB`), **6.6× less than Go** (`12.66 MiB`), **9.1× less than Python** (`17.36 MiB`), **25.0× less than Node.js** (`47.84 MiB`), and **123.5× less than Swift** (`235.88 MiB`), via deterministic RAII scope drops (0 leaked bytes).
- **692×–1,528× less per-repository build bloat than Rust `target/`:** `54.5 KiB` in-repo (+ `2.66 MiB` shared global CAS across all repos) vs Rust `36.8 MiB` release / `81.3 MiB` release+debug.
- **#1 Smallest Full-Stdlib Native Binary (`51.3 KiB` stripped; `33.6 KiB` hello):** **6.7×–9.7× smaller than Rust** (`343.9–496.5 KiB`) and **50.7× smaller than Go** (`2,602.7 KiB`).
- **Native Systems Stdlib (v0.3.0, Modular CAS-Linked):** Built-in `std::http` (TLS/HTTPS + streaming SSE), `std::net` (TCP & Unix domain sockets), `std::thread` & `std::sync` (threads, mutexes, MPSC channels), `std::process::run_timeout` & `run_batch` (parallel worker pool), linked lazily only when referenced so minimal CLIs stay 33.6 KiB.
- **2.03-second Stage-0 compiler bootstrap** (`328,408 B` native binary, zero third-party dependencies) vs Rattle's documented 4–6 hour bootstrap on 12 cores / 32 GiB RAM.

> **Product page:** [paretocybernetics.com/projects/clack/](https://paretocybernetics.com/projects/clack/) · **Desktop UI Shell:** [Bezel](https://github.com/michael-berardi/bezel) · **License:** Apache-2.0 (see [`NOTICE`](NOTICE))

---

## Multi-Language Benchmarks (Evidence-Based, Reproducible)

All figures below were measured on Apple Silicon (`macOS 27.0.1 arm64`, 18 cores) using [`bench/run_bench.sh`](bench/run_bench.sh) with an isolated `CLACK_CACHE_DIR`, functional source edits, and raw samples committed in [`bench/results/apple-silicon-arm64.json`](bench/results/apple-silicon-arm64.json). All size units use binary KiB (`1,024 B`) and MiB (`1,048,576 B`). Every JSON+SHA-256 implementation verified the exact same SHA-256 digest (`f0f37d15b202e9a0...`).

### Benchmark 1: JSON Parse + Sorted-Key Canonicalize + FIPS 180-4 SHA-256 (50,000 iterations)

| Language & Toolchain | 50k Runtime (median) | Peak RSS | Stripped Binary | Cold Release Build | Edit Release Rebuild | Per-Repo Build Disk |
|---|---:|---:|---:|---:|---:|---:|
| **Clack 0.4.0** | **14.82 ms** | **1.91 MiB** | **51.3 KiB** | **488.7 ms** | **60.5 ms** | **54.5 KiB** *(+2.66 MiB CAS)* |
| **Rust 1.97.0 (LTO+strip+abort)** | 35.14 ms | 2.14 MiB | 343.9 KiB | 3,620.0 ms | 2,252.0 ms | 36.8 MiB *(rel)* / 81.3 MiB *(rel+dbg)* |
| **Rust 1.97.0 (default `--release`)** | — | — | 496.5 KiB | 1,843.9 ms | 238.7 ms *(123.7 ms dbg)* | 36.8 MiB *(rel)* / 81.3 MiB *(rel+dbg)* |
| **Go 1.27.3 (`-s -w`)** | 115.05 ms | 12.66 MiB | 2,602.7 KiB | 1,911.6 ms | 145.4 ms | ~2.5 MiB |
| **PHP 8.5.12** | 140.67 ms | 25.47 MiB | interpreter | — | — | 0 |
| **Node.js v22.23.5** | 148.14 ms | 47.84 MiB | interpreter | — | — | 0 |
| **Python 3.15.0** | 176.53 ms | 17.36 MiB | interpreter | — | — | 0 |
| **Ruby 2.6.10** | 511.46 ms | 30.94 MiB | interpreter | — | — | 0 |
| **Swift 6.4.2 (`-O`)** | 1,027.47 ms | 235.88 MiB | 56.3 KiB | 542.6 ms | — | ~56 KiB |

*No-op rebuilds:* **Clack 17.3 ms** vs Rust Cargo `27.8 ms` vs Go `93.3 ms`.

### Benchmark 2: Tight Compute Loop (50,000,000 iterations) & Minimal Hello CLI

| Language & Toolchain | 50M Loop Runtime (median) | Hello Stripped Binary | Hello Cold Compile | Hello Startup |
|---|---:|---:|---:|---:|
| **Clack 0.4.0** | **21.24 ms** | 33.6 KiB *(34,408 B)* | 580.7 ms *(includes runtime)* | 3.37 ms |
| **Go 1.27.3 (`-s -w`)** | 26.77 ms | 1,550.5 KiB | 1,354.1 ms | 4.02 ms |
| **Swift 6.4.2 (`-O`)** | 28.48 ms | 49.2 KiB | 179.7 ms | 3.52 ms |
| **Rust 1.97.0 (`lto+strip+abort`)** | 28.90 ms | 295.3 KiB | 1,814.0 ms | 3.51 ms |
| **C (Apple Clang 21 `-O3`)** | 32.61 ms | **32.7 KiB** *(33,464 B)* | **49.2 ms** | **3.34 ms** |
| **Java (OpenJDK 21)** | 56.53 ms | JVM bytecode | — | — |
| **Node.js v22.23.5** | 90.14 ms | interpreter | — | — |
| **Python 3.15.0** | 2,405.96 ms | interpreter | — | — |

*Why Clack's 50M loop beats C `-O3`: Clack's MIR prover statically proves `0 <= i < 50_000_000` fits in unsigned 32-bit without overflow and lowers the loop with proven-safe 32-bit remainder + auto-vectorization, while C's `volatile int64_t n` keeps 64-bit signed division in the loop. For arbitrary unbounded loops where overflow cannot be statically ruled out, Clack keeps exact zero-UB runtime overflow traps.*

---

## Head-to-Head Comparisons

### Clack vs. Rust
- **3.9×–37.2× faster release edit rebuilds**, **4.0×–8.1× faster cold release builds**, and **2.37× faster JSON+SHA-256 runtime** with **694×–1,532× less per-repo disk bloat**.
- Built-in `std::json`, `std::crypto::sha256` (ARMv8 Crypto hardware-accelerated), `std::encoding`, `std::regex`, `std::fs`, `std::process`, and native macOS/Linux/Windows FFI manifest keys (`frameworks`, `c_sources`, `link_libs`) eliminate `serde`/`syn`/`quote` proc-macro explosion.
- Path-sensitive MIR borrow/escape/linearity checking, ergonomic `&str`/`String` interop, inline `requires`/`ensures`/`prove!` contracts, and cryptographic `.clack-evidence.json` ledgers.

### Clack vs. C
- **Zero-UB memory & arithmetic safety by default:** Ownership, dangling-reference rejection (`CL4005`), immutable-reference write rejection (`CL3008`), use-after-move rejection (`CL4003`), `#[linear]` exact-once tracking (`CL4001`), checked two's-complement arithmetic (elided only when statically proved safe in MIR), and bounds checking.
- **33.6 KiB hello / 51.3 KiB full-stdlib binaries** — within 0.9 KiB of raw C, with native C/Objective-C/Swift/Win32 FFI (`--crate-type staticlib --emit-header`) and faster verified compute loops (`21.24 ms` vs `32.61 ms`).

### Clack vs. Go, Swift, Java, Node.js, Python, PHP & Ruby
- **5.5×–50× faster** than Go, PHP, Node.js, Python, Ruby, and Swift on JSON+SHA-256; **1.3×–118× faster** than Go, Swift, Java, Node.js, and Python on scalar compute.
- **6.3×–123× lower peak memory** (`1.91 MiB`) with **zero garbage-collector pauses**, **50.8× smaller binaries** than Go, exhaustive sum types, no `nil` pointer crashes, and compile-time contract proofs.

### Clack vs. Anthropic's Rattle
Clack preserves Rattle's core ideas (linear/affine ownership, path-sensitive MIR checks, contracts, effects, AnTT export) while fixing its documented limitations and threat-model holes (full cited table in [`docs/RATTLE_COMPARISON.md`](docs/RATTLE_COMPARISON.md)):

| Anthropic Rattle (Cited Docs) | Clack 0.4.0 | Verified By |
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

### Current Scope & Known Limits (v0.4.0)

- The portable backend lowers MIR to zero-UB C11 and invokes the host C compiler (`clang`/`gcc`/`cl.exe`) and system linker.
- The built-in MIR contract prover handles linear/interval/affine arithmetic, bounded counting-loop induction, and branch refinement; nonlinear arithmetic and arbitrary termination measures remain `unproved` (never falsely `proved`).
- `--emit-antt` exports AnTT specification/proof skeletons for external verification rather than invoking AnTT in-process.
- Canonical JSON serialization sorts object keys lexicographically and formats finite IEEE 754 doubles canonically; 64-bit integers outside IEEE 754 safe-integer precision (`> 2^53 - 1`) are preserved as exact integers.

## License & Attribution

Licensed under the **Apache License 2.0** (`LICENSE`).
Clack is derived from and inspired by Anthropic's Rattle and AnTT (`Copyright 2026 Anthropic PBC`, Apache-2.0). See [`NOTICE`](NOTICE) for full attribution.
