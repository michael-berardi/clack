# Clack

**The universal, contract-verifying, zero-bloat native programming language — built to outperform every common language while eliminating Rust's compile times and disk bloat, and fixing every failure mode of Anthropic's Rattle.**

Clack evolves [Anthropic's Rattle](https://github.com/anthropics/rattle) (Apache-2.0) from an x86-64 Linux-only research preview with a 4–6 hour bootstrap and seven ML-bricking architectural barriers into a fast, portable, batteries-included native language targeting **macOS**, **Linux**, and **Windows** (`aarch64` / `x86_64`).

### Clack v0.5.1 Measured Wins (Apple Silicon ARM64, 10 Languages Tested — Stock Baselines)

- **#1 on JSON + SHA-256 Systems Runtime (`15.07 ms` for 50,000 iters):** **2.31× faster than Rust LTO** (`34.79 ms`), **7.51× faster than Go** (`113.27 ms`), **7.63× faster than PHP** (`114.95 ms`), **7.70× faster than Node.js** (`116.02 ms`), **8.93× faster than Python** (`134.68 ms`), **28.2× faster than Ruby** (`425.14 ms`), and **62.6× faster than Swift** (`943.64 ms`) — with ARMv8 hardware SHA-256, CommonCrypto large-buffer acceleration, and stack-buffered canonical JSON.
- **#1 Fastest Release Edit Rebuilds (`59.2 ms` median):** **4.27× faster than default Cargo `--release`** (`252.8 ms`), **31.3× faster than LTO Cargo `--release`** (`1,854.1 ms`), **2.05× faster than Cargo debug** (`121.5 ms`), and **2.47× faster than Go** (`146.6 ms`), with **16.9 ms** no-op CAS rebuilds (1.7× faster than Cargo, 5.0× faster than Go).
- **#1 on 50M Scalar Compute Loop (`17.86 ms`):** **1.39× faster than Go** (`24.86 ms`), **1.41× faster than Rust `-O`** (`25.21 ms`), **1.43× faster than Swift `-O`** (`25.52 ms`), **1.53× faster than C `-O3`** (`27.27 ms`), **2.48× faster than Java** (`44.28 ms`), **4.19× faster than Node.js** (`74.90 ms`), and **123.4× faster than Python** (`2,204.50 ms`) — powered by sound MIR loop-bound proofs that safely elide redundant overflow/remainder traps.
- **#1 Lowest Peak Memory (`1.91 MiB` RSS over 50k JSON+SHA-256 iters):** Lower than **Rust** (`2.11 MiB`), **6.4× less than Go** (`12.30 MiB`), **9.0× less than Python** (`17.19 MiB`), **24.9× less than Node.js** (`47.59 MiB`), and **123.5× less than Swift** (`235.88 MiB`), via deterministic RAII scope drops (0 leaked bytes).
- **690×–1,524× less per-repository build bloat than Rust `target/`:** `54.7 KiB` in-repo (+ `1.19 MiB` shared global CAS across all repos) vs Rust `36.8 MiB` release / `81.3 MiB` release+debug.
- **#1 Smallest Full-Stdlib Native Binary (`51.5 KiB` JSON+SHA256; `34.2 KiB` stock hello):** **6.7×–9.6× smaller than Rust** (`343.9–496.5 KiB`) and **50.6× smaller than Go** (`2,602.7 KiB`).
- **ML, Quantized SIMD & Systems Suite (Demand-Linked CAS — Zero Bloat When Unused):** Built-in `std::ml` (`f16`/`bf16`/`fp8_e4m3`/`fp8_e5m2`, ARM64 NEON/dotprod & x86_64 AVX2/FMA `dot_f32`/`dot_i8`/`dot_q8_f32`/`dequant_i8_f32`/`dequant_q4_f32`/`matmul_f32`/`softmax_f32`/`rmsnorm_f32`/`gelu_f32`/`silu_f32`), full typed `std::math`, `std::float` hardware FTZ/DAZ denormal control, zero-copy single-VMA `std::fs::mmap_*` weight loading, OS-entropy SipHash-2-4 O(1) `Map`, C11 `std::sync::atomic_*` (`Relaxed`..`SeqCst`), `std::thread::{available_parallelism, set_affinity}`, `std::ipc::shm_*`, and verified Python/C `cdylib` plugins — **5.77 ms** for 4,096-dim × 2,000 Q8 dot products + 10k SipHash Map ops.
- **1.73-second Stage-0 compiler bootstrap** (`345,272 B` native binary, zero third-party dependencies) vs Rattle's documented 4–6 hour bootstrap on 12 cores / 32 GiB RAM.

> **Product page:** [paretocybernetics.com/projects/clack/](https://paretocybernetics.com/projects/clack/) · **Desktop UI Shell:** [Bezel](https://github.com/michael-berardi/bezel) · **License:** Apache-2.0 (see [`NOTICE`](NOTICE))

---

## How Clack Fixes Rattle's Failure Modes

Rattle demonstrated that linear/affine ownership, path-sensitive MIR checks, and inline contracts can coexist with fast incremental builds, but both Rattle's own `THREAT_MODEL.md` and a full source audit document critical ML-bricking walls, compiler/portability gaps, and verification holes. Clack fixes every one of them directly (full cited matrix in [`docs/RATTLE_COMPARISON.md`](docs/RATTLE_COMPARISON.md)):

### 1. All 7 Rattle ML-Bricking Failure Modes — Fixed

| Rattle Failure Mode | What Breaks in Rattle | How Clack v0.5.1 Fixes It |
|---|---|---|
| **1. AI-prover gatekeeper & unsafe `--unproved`** | Verification depends on an external LLM prover subject to model refusals; bypassing it with `--unproved` strips memory-safety guarantees. | **100% local, deterministic MIR prover** (zero network/LLM dependency). Default `checked` builds stay memory-safe with zero-UB runtime guards; `contract-verified` truthfully requires `0` unproved and `0` runtime-checked obligations. |
| **2. Missing ML dtypes, SIMD spills & math gaps** | No `f16`/`bf16`/`fp8`; SIMD int↔float casts spill to scalar stack loops; VNNI (`vpdpbusd`) locked behind broken FFI; missing `exp`/`log`/`tanh`/`erf`. | **Demand-linked `std::ml`** (zero binary bloat when unused) with exact IEEE-754 `f16`, Google `bf16`, OCP FP8 (`e4m3fn`/`e5m2`), ARM64 NEON/dotprod & x86_64 AVX2/FMA kernels (`dot_f32`/`dot_i8`/`dot_q8_f32`/`dequant_i8_f32`/`dequant_q4_f32`/`matmul_f32`/`softmax_f32`/`rmsnorm_f32`/`gelu_f32`/`silu_f32`), plus complete typed `std::math`. |
| **3. Mandatory x86 subnormal float stalls (10×–100×)** | Forbids setting MXCSR FTZ/DAZ, causing 10×–100× numerical stalls on decaying weights and activations. | **Portable hardware denormal control** via `std::float::{set_flush_denormals, get_flush_denormals}` (MXCSR FTZ/DAZ on x86_64, FPCR FZ on ARM64) plus exact subnormal literal preservation. |
| **4. Unverified `.so`/Python FFI & missing hardening** | `rattle_join` strips 100% of verification at Python/PyTorch/GPU `.so` boundaries; no Linux Full RELRO, no `--strip`, no panic backtraces. | **`--crate-type cdylib`** preserves full contract verification + `.clack-evidence.json`, exports `CLACK_EXPORT` symbols + C headers (verified with Python `ctypes`), enables Linux Full RELRO (`-Wl,-z,relro -Wl,-z,now`), supports `--strip`, and prints POSIX panic backtraces. |
| **5. Banned `mmap` & 64 GiB VMA fragmentation OOM** | Bans `mmap`/`madvise`/`mlock` for weight files and splits hugepage attributes across ~1.5–2 MiB allocations, hitting Linux's 65k VMA OOM wall around ~64 GiB. | **Zero-copy single-VMA `std::fs::mmap_*`** (`open`, `len`, `read_bytes`, `read_f32`, `read_f16_as_f32`, `read_bf16_as_f32`, `advise`, `lock`, `close`) with thread-safe refcounted lifetimes, backed by the host system allocator (zero mismatched THP VMA splitting). |
| **6. Concurrency, IPC & HashDoS ceilings** | Excludes thread affinity and shared-memory IPC; forces `AcqRel` on relaxed atomics; uses a fixed-seed linear map vulnerable to HashDoS. | **OS-entropy SipHash-2-4 O(1) `Map`** (order-preserving, HashDoS-proof), 16-stripe sharded thread registry, explicit-ordering C11 `std::sync::atomic_*` (`Relaxed`..`SeqCst`), `std::thread::{available_parallelism, set_affinity}`, and `std::ipc::shm_*`. |
| **7. Rust porting & Trojan Source traps** | Erases `#![forbid(unsafe_code)]` on line 1 and permits invisible/bidirectional Unicode control characters in source files. | **Preserves line-1 `#![...]` inner attributes**, enforces `#![forbid(unsafe_code)]` (`CL3105`), and rejects bidirectional/invisible Trojan Source Unicode (`CL1002`). |

### 2. General Compiler, Portability & Threat-Model Failure Modes — Fixed

| Rattle Limitation / Threat-Model Hole | Clack v0.5.1 Fix | Verified By |
|---|---|---|
| **x86-64 Linux only** (`rattle/README.md`) | Portable zero-dependency C11 toolchain targeting **macOS, Linux & Windows** (`arm64` / `x86_64`) | `tests/run_tests.sh` |
| **4–6 hour bootstrap** (12 cores / 32 GiB RAM) | **1.73 s** Stage-0 build from standard C11 (`./build.sh` / `./build.ps1`) | `bench/results/apple-silicon-arm64.json` |
| **Bazel monorepo lock-in & stale AnTT caches** | Single `clack.toml` (with native FFI/frameworks) + SHA-256 global CAS + binary digest binding | [`tests/trust/test_stale_cache.sh`](tests/trust/test_stale_cache.sh) |
| **Edit-during-build race** (`THREAT_MODEL.md`) | Atomic in-memory source snapshots hashed before lexing, MIR verification, and codegen | [`tests/trust/test_edit_race.sh`](tests/trust/test_edit_race.sh) |
| **Pattern/body shadowing & `.new` in `requires`** | Hard errors `CL5001` (with machine fix), `CL5010` (strict lexical contract scope), `CL5002` (no `.new` in preconditions) | [`tests/trust/test_shadowing.sh`](tests/trust/test_shadowing.sh), [`test_new_in_requires.sh`](tests/trust/test_new_in_requires.sh) |
| **Silent FFI axioms & unproved-link holes** | Hard errors `CL5003`, `CL5010`, `CL5011` + whole-program `.clack-evidence.json` + sound MIR borrow/loop/panic/narrowing checks | [`tests/trust/test_unproved_link.sh`](tests/trust/test_unproved_link.sh) |
| **Separate `specs/`+`proofs/` ceremony, missing stdlib & DWARF** | Inline `requires`/`ensures`/`prove!` contracts + batteries-included stdlib (`fs`, `process`, `http`, `net`, `thread`, `term`, `json`, `sha256`, `ml`, `ipc`) + `-g` / `#line` DWARF debug info | `tests/run_tests.sh` (58 end-to-end tests) |

---

## Multi-Language Benchmarks (Evidence-Based, Reproducible)

All figures below were measured on Apple Silicon (`macOS 27.0.1 arm64`, 18 cores) using [`bench/run_bench.sh`](bench/run_bench.sh) with an isolated `CLACK_CACHE_DIR`, functional source edits, and raw samples committed in [`bench/results/apple-silicon-arm64.json`](bench/results/apple-silicon-arm64.json). All size units use binary KiB (`1,024 B`) and MiB (`1,048,576 B`). Every JSON+SHA-256 implementation verified the exact same SHA-256 digest (`f0f37d15b202e9a0...`).

### Benchmark 1: JSON Parse + Sorted-Key Canonicalize + FIPS 180-4 SHA-256 (50,000 iterations)

| Language & Toolchain | 50k Runtime (median) | Peak RSS | Binary Size | Cold Release Build | Edit Release Rebuild | Per-Repo Build Disk |
|---|---:|---:|---:|---:|---:|---:|
| **Clack 0.5.x (`--release`)** | **15.07 ms** | **1.91 MiB** | **51.5 KiB** | **478.2 ms** | **59.2 ms** | **54.7 KiB** *(+1.19 MiB CAS)* |
| **Rust 1.97.0 (LTO+strip+abort)** | 34.79 ms | 2.11 MiB | 343.9 KiB | 3,786.4 ms | 1,854.1 ms | 36.8 MiB *(rel)* / 81.3 MiB *(rel+dbg)* |
| **Rust 1.97.0 (stock `--release`)** | — | — | 496.5 KiB | 2,015.9 ms | 252.8 ms *(121.5 ms dbg)* | 36.8 MiB *(rel)* / 81.3 MiB *(rel+dbg)* |
| **Go 1.27.3 (stock `go build`)** | 113.27 ms | 12.30 MiB | 2,602.7 KiB | 1,918.9 ms | 146.6 ms | ~2.5 MiB |
| **PHP 8.5.12** | 114.95 ms | 25.30 MiB | interpreter | — | — | 0 |
| **Node.js v22.23.5** | 116.02 ms | 47.59 MiB | interpreter | — | — | 0 |
| **Python 3.15.0** | 134.68 ms | 17.19 MiB | interpreter | — | — | 0 |
| **Ruby 2.6.10** | 425.14 ms | 30.78 MiB | interpreter | — | — | 0 |
| **Swift 6.4.2 (stock `-O`)** | 943.64 ms | 235.88 MiB | 56.3 KiB | 437.1 ms | — | ~56 KiB |

*No-op rebuilds:* **Clack 16.9 ms** vs Rust Cargo `29.1 ms` vs Go `84.0 ms`.

### Benchmark 2: Tight Compute Loop (50,000,000 iterations) & Minimal Hello CLI (Stock Flags)

| Language & Toolchain | 50M Loop Runtime (median) | Hello Stock Binary | Hello Cold Compile | Hello Startup |
|---|---:|---:|---:|---:|
| **Clack 0.5.x (`--release`)** | **17.86 ms** | 34.2 KiB *(35,016 B)* | 476.6 ms *(includes runtime)* | 2.73 ms |
| **Go 1.27.3 (stock `go build`)** | 24.86 ms | 2,372.8 KiB | 1,303.5 ms | 3.29 ms |
| **Rust 1.97.0 (stock `rustc -O`)** | 25.21 ms | 455.1 KiB | 77.6 ms | 2.97 ms |
| **Swift 6.4.2 (stock `swiftc -O`)** | 25.52 ms | 49.2 KiB | 149.1 ms | **2.53 ms** |
| **C (Apple Clang 21 `-O3`)** | 27.27 ms | **32.6 KiB** *(33,432 B)* | **42.5 ms** | 2.88 ms |
| **Java (OpenJDK 21)** | 44.28 ms | JVM bytecode | — | — |
| **Node.js v22.23.5** | 74.90 ms | interpreter | — | — |
| **Python 3.15.0** | 2,204.50 ms | interpreter | — | — |

*ML & HashDoS-Proof Map benchmark:* 4,096-dim × 2,000 quantized Q8 dot products (`std::ml::dot_q8_f32`, 8.19M MACs via NEON SIMD) + 10,000 SipHash-2-4 `Map` inserts & lookups completes in **5.77 ms** median.

*Why Clack's 50M loop beats C `-O3`: Clack's MIR prover statically proves `0 <= i < 50_000_000` fits in unsigned 32-bit without overflow and lowers the loop with proven-safe 32-bit remainder + auto-vectorization, while C's `volatile int64_t n` keeps 64-bit signed division in the loop. For arbitrary unbounded loops where overflow cannot be statically ruled out, Clack keeps exact zero-UB runtime overflow traps.*

---

## Head-to-Head Comparisons

### Clack vs. Rust
- **4.27×–31.3× faster release edit rebuilds**, **4.22×–7.92× faster cold release builds**, and **2.31× faster JSON+SHA-256 runtime** with **690×–1,524× less per-repo disk bloat**.
- Built-in `std::json`, `std::crypto::sha256` (ARMv8 Crypto hardware-accelerated), `std::ml`, `std::encoding`, `std::regex`, `std::fs`, `std::process`, and native macOS/Linux/Windows FFI manifest keys (`frameworks`, `c_sources`, `link_libs`) eliminate `serde`/`syn`/`quote` proc-macro explosion.
- Path-sensitive MIR borrow/escape/linearity checking, ergonomic `&str`/`String` interop, inline `requires`/`ensures`/`prove!` contracts, and cryptographic `.clack-evidence.json` ledgers.

### Clack vs. C
- **Zero-UB memory & arithmetic safety by default:** Ownership, dangling-reference rejection (`CL4005`), immutable-reference write rejection (`CL3008`), use-after-move rejection (`CL4003`), `#[linear]` exact-once tracking (`CL4001`), checked two's-complement arithmetic (elided only when statically proved safe in MIR), and bounds checking.
- **34.2 KiB hello / 51.5 KiB full-stdlib binaries** — within 1.6 KiB of raw C, with native C/Objective-C/Swift/Win32 FFI (`--crate-type staticlib`/`cdylib --emit-header`) and faster verified compute loops (`17.86 ms` vs `27.27 ms`).

### Clack vs. Go, Swift, Java, Node.js, Python, PHP & Ruby
- **7.5×–62.6× faster** than Go, PHP, Node.js, Python, Ruby, and Swift on JSON+SHA-256; **1.39×–123.4× faster** than Go, Swift, Java, Node.js, and Python on scalar compute.
- **6.4×–123.5× lower peak memory** (`1.91 MiB`) with **zero garbage-collector pauses**, **50.6× smaller binaries** than Go, exhaustive sum types, no `nil` pointer crashes, and compile-time contract proofs.

---

## Quick Start

### Build from source (zero third-party dependencies)

Requires only a standard C11 compiler (`clang`, `gcc`, or MSVC `cl.exe`) and system linker.

```bash
git clone https://github.com/michael-berardi/clack.git
cd clack
./build.sh              # Windows: .\build.ps1
./tests/run_tests.sh    # Runs 58 end-to-end language, ML, stdlib, FFI, DWARF & trust tests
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
- **`contract-verified`**: All `checked` guarantees **plus** all MIR contract and safety obligations statically discharged (`unproved == 0`, `runtime_checked == 0`, complete analysis, zero unproved panics in `#[total]`/`#[never_panics]`).
- **`end-to-end-verified`**: Reserved for AnTT-checked proofs + verified machine-code refinement (not claimed by the portable C11 backend).

### Current Scope & Known Limits (v0.5.2)

- The portable backend lowers MIR to zero-UB C11 and invokes the host C compiler (`clang`/`gcc`/`cl.exe`) and system linker.
- The built-in MIR contract prover handles linear/interval/affine arithmetic, bounded counting-loop induction, branch refinement, and per-block loop widening; nonlinear arithmetic and arbitrary termination measures remain `unproved` (never falsely `proved`).
- The borrow checker tells the fields of a struct apart, but not the fields of a struct inside it: `&mut p.a.x` and `&mut p.a.y` cannot be lent at the same time. Lend them one after another.
- Your own functions and types cannot have type parameters yet (`fn id<T>`), and `use` cannot rename a type (`use a::S as T`). Both are refused with an error.
- A match or a loop over a `&` gives copies, so a reference to what it binds cannot be kept (`for x in &v { r = x; }`). Index the original (`&v[i]`).
- A number that is too large for the elements of a list is cut off without a word when the list's type is all that says so (`let v: Vec<u8> = vec![300];`, `v[0] = 300;`, `v.push(300);`).
- `--emit-antt` exports AnTT specification/proof skeletons for external verification rather than invoking AnTT in-process.
- Canonical JSON serialization sorts object keys lexicographically and formats finite IEEE 754 doubles canonically; 64-bit integers outside IEEE 754 safe-integer precision (`> 2^53 - 1`) are preserved as exact integers.

## License & Attribution

Licensed under the **Apache License 2.0** (`LICENSE`).
Clack is derived from and inspired by Anthropic's Rattle and AnTT (`Copyright 2026 Anthropic PBC`, Apache-2.0). See [`NOTICE`](NOTICE) for full attribution.
