# Changelog

## v0.5.2 (2026-12-21)

### Soundness
- A `&mut` reference can no longer be lent twice at once, and what it came from can no longer be moved or changed while it is lent. This now also covers `&mut *x`, `(*x).push(..)` and `*x = ..`, a field or element behind a reference, a reference kept in a struct, array, `Vec` or `Option`, a `match` binding and a `for` variable (`CL4004`, `CL4003`).
- A reference to a local can no longer outlive it by being returned in a wrapper, or by being stored in something the caller holds, directly or through another function (`CL4005`). 0.5.1 compiled such programs, and they read freed memory.
- A change made through a `&mut` always reaches the thing itself. In these cases the program changed a copy instead, without a word: `for x in &mut v` and `v.iter_mut()`, `match &mut o { Some(x) => .. }`, a `&mut` in a `vec![..]`, array or tuple whose type is not written, and `let r = &mut s` for a `String`. **If your code worked around this (by writing the changed value back, say), it now takes effect twice.**
- A value taken out of an `Option`, `Vec`, tuple or `match` without its type written is moved like any other, so it cannot be used a second time (`CL4003`). Before, two names could hold one `&mut`.
- Whether a method consumes, borrows or changes its receiver is decided by the receiver's own type. Two types with a method of the same name could be confused before.
- `std::` paths always name the standard library. A user function with the same last name (`parse`, `run`, ...) was picked instead by the type checker and by contract checking.
- `crate::`, `super::` and `self::` paths, nested modules and `use` name exactly one item, and never a local variable that has the item's name. Before, only the last part of a path was looked at, so a call, and the contract checked for it, could belong to another module's function.
- The borrow rules were compared with `rustc` on 15,700 generated programs, and every one with a conflicting or escaping borrow was refused. So were 370 of the 6,204 valid ones, mostly because Clack is stricter in one respect: two fields of one struct cannot be lent at the same time when one of them is `&mut`. This now holds for `(*r).a` and `(*r).b` too.

### Language
- `*x = ..`, `*x += ..` and `x.field = ..` work for the `x` of `for x in &mut v`, of `v.iter_mut()` and of `match &mut o`. They were refused as "assignment to an immutable place".
- `let b: &mut T = a` lends `a`, as in Rust, instead of giving it away.
- Modules may reuse a function or constant name; `alpha::who()` and `beta::who()` are now distinct, including as `std::thread::spawn` entry points. An unqualified name that fits several modules, or that two `use` lines bring in, is refused as ambiguous (`CL3002`), and so are two types with one name. Before, such programs failed in the C compiler or used the first constant found.
- `Vec::new()`, `Map::new()`, `String::from(..)` and the like always are the library's. A type of your own with a `new(n)` or `from(n)` made every one of them in the program fail with "wrong number of arguments", and two types could not both have a `new`.
- A type means the same by a path (`a::S`, `crate::a::S`) and by an alias (`type Id = i64;`) as by its own name. Aliases of numbers, strings and vectors were refused as "expected Id, found i64".
- `use a::{b, c as d, e::{self, f}};` works for functions, constants and modules: groups and aliases were parsed but had no effect. A type cannot be renamed by `use` yet.
- A function or type with type parameters of its own (`fn id<T>`) is refused with a Clack error (`CL3003`) instead of one from the C compiler. They have never worked.
- A name inside a constant's initializer always means what it means where the constant is written, never a local variable where it is used.
- `let r: &i64 = &v[0]` and `f(&v[0])` work. References to elements were refused as "found &_"; now they are checked against the element's real type.
- Passing a `&mut T` variable lends it instead of consuming it when the function or method only uses it (no reference in its result or behind its other parameters). Elsewhere it is still given away; write `&mut *x` to keep it.
- `std::regex` supports `{n}`, `{n,}` and `{n,m}`. These patterns used to match nothing, silently. Patterns that would expand past a fixed size are refused, so they cannot exhaust memory.

### Build
- Editing a header that a project's C source includes, or a library it links, now rebuilds the program. Only the C sources themselves were in the cache key, so the old program was returned. Headers and libraries are found the way the compiler finds them: next to the source, through the project's `-I`, `-L`, `-l`, `-include` and `-F` options, and through `CPATH`, `C_INCLUDE_PATH` and `LIBRARY_PATH`. Where only the C compiler can tell which file is meant (`#include MACRO`, `@file`), the result is not cached.
- The cache key includes the C toolchain's environment (`MACOSX_DEPLOYMENT_TARGET`, `SDKROOT`, `CPATH`, `AR` and the like) and the versions of `pkg-config` packages, so a binary built for one macOS version is never answered with one cached for another.

## v0.5.1 (2026-12-21)

### Verifier Scalability & Range-Loop Polish
- Upgraded `for i in lo..hi` MIR lowering to single-pass sound abstract iteration over snapshotted `lo`/`hi` bounds (eliminates synthetic `var + 1` overflow obligations and double-walk overhead).
- Added sound per-block interval/fact widening after 32 visits in unannotated functions (`verify.c`), eliminating O(2^N) `analysis_limit` blowups on large multi-branch CLI dispatch functions while keeping full path sensitivity on contract-annotated functions.
- Raised `verify.c` per-function step budget to 65,536.

## v0.5.0 (2026-12-21)

### Machine Learning, Quantized SIMD & Systems Suite (Demand-Linked CAS)
- Added demand-linked `runtime/clack_ml.c` module (`std::ml`, `std::float`, `std::fs::mmap_*`, `std::ipc::shm_*`) — zero binary-size or compile-time cost for non-ML programs.
- Added exact IEEE-754 `f16`, Google `bf16`, and OCP FP8 (`e4m3fn`, `e5m2`) conversion APIs (`std::ml::f16_to_f32`, `f32_to_f16`, `bf16_to_f32`, `f32_to_bf16`, `fp8_e4m3_*`, `fp8_e5m2_*`).
- Added ARM64 NEON / dotprod (`vdotq_s32`) & x86_64 AVX2 / FMA SIMD kernels: `dot_f32`, `dot_f64`, `dot_i8`, `dot_q8_f32`, `dequant_i8_f32`, `dequant_q4_f32`, `matmul_f32` (with overflow guards), `softmax_f32`, `rmsnorm_f32`, `gelu_f32`, `silu_f32`, `bytes_to_f32`, `f32_to_bytes` — all runtime-checked for element width (`elem_size`).
- Added portable hardware denormal control (`std::float::set_flush_denormals`, `get_flush_denormals` via MXCSR FTZ/DAZ on x86_64 and FPCR FZ on ARM64).
- Added zero-copy single-VMA read-only file mapping (`std::fs::mmap_open`, `mmap_len`, `mmap_read_bytes`, `mmap_read_f32`, `mmap_read_f16_as_f32`, `mmap_read_bf16_as_f32`, `mmap_advise`, `mmap_lock`, `mmap_close`) with thread-safe refcounted slot lifetimes.
- Added shared-memory IPC (`std::ipc::shm_create`, `shm_open`, `shm_write`, `shm_read`, `shm_close`, `shm_unlink`).
- Expanded typed `std::math` (`f32` and `f64` aware): `exp`, `exp2`, `expm1`, `log`, `log2`, `log10`, `log1p`, `sinh`, `cosh`, `tanh`, `atan`, `erf`, `erfc`, `cbrt`, `hypot`, `fma`, `copysign`, `trunc`, `isfinite`, `isnan`, `isinf`, `signbit`.
- Upgraded `Map<String, V>` (`ClackMap`) from O(N) linear scan to OS-entropy-seeded **SipHash-2-4** O(1) open-addressed indexing (HashDoS-proof, insertion-order preserved).
- Sharded `clack_thread.c` handle registry across 16 independent lock stripes and added explicit-ordering C11 `std::sync::atomic_*` (`Relaxed`..`SeqCst`), `std::thread::available_parallelism`, and `std::thread::set_affinity`.
- Added `std::fs::append_str` (O(1) atomic append) and fixed macOS XNU `setpgid` EPERM race in concurrent timed `std::process::run_batch`.

### Soundness, Security & Compiler Quality
- Closed MIR/C11 soundness & evaluation-order mismatches: single evaluation for `[x; n]` and `vec![x; n]`, post-RHS bounds/map re-check on indexed and projected indexed stores, snapshotted `for i in lo..hi` bounds with loop-exit drop cleanup, aligned `while` invariant placement, lexical stale-local shadow protection, slice/unknown-to-fixed-array rejection, array/slice resize rejection, side-effect `pure_cond` guard in `refine()`, signed/unsigned and width-narrowing rejection, aggregate ordering comparison rejection, transitive reference receiver-loan tracking, `MIXED` linear join, and `.unwrap()`/`?`/guarded-match panic effects in `#[total]`/`#[never_panics]`.
- Made `contract-verified` truthful: requires zero `unproved`, zero `runtime_checked`, complete analysis, and valid FFI axioms; added structured proof summary to `verify --json`.
- Fixed line-1 `#![...]` inner attributes (no longer skipped as shebangs), enforced `#![forbid(unsafe_code)]` (`CL3105`), and rejected bidirectional/invisible Unicode controls (`CL1002`).
- Fixed `clack_json_array_set` mixed-arena cleanup leak, `TokenList` memory leaks, exact `f32`/`f64`/subnormal & integer literal suffix preservation, and embedded NUL string literals.
- Replaced O(N²) MIR proof lookup in `codegen_c.c` with an O(1) per-function hash index; preallocated vector literals and bulk-copied `.as_bytes()`.
- Hardened Linux ELF links with Full RELRO (`-Wl,-z,relro -Wl,-z,now`), added `CLACK_EXPORT` visibility for verified `cdylib` plugins, added `--strip`, and added POSIX crash backtraces on panic.
- Updated `bench/bench.py` to run stock compiler baselines and added an ML Q8 dot-product + 10k SipHash Map benchmark.

## v0.4.1 (2026-12-20)
- Added `std::term` (raw mode, cols/rows, key input) and `std::process::pipe_*` bidirectional streaming pipes.

## v0.4.0 (2026-12-20)
- Added first-class `.clack` extension, `#!` shebang scripts, and `clack -e` CAS-cached inline eval.

## v0.3.0 (2026-12-20)
- Added demand-linked `std::http` (TLS/SSE), `std::net` (TCP/Unix), `std::thread` & `std::sync`, and modular CAS runtime.

## v0.2.0 (2026-12-20)
- Added ARMv8 HW SHA-256, arena JSON, loop-bound proofs, `-dead_strip`, and native FFI manifests.

## v0.1.0 (2026-12-19)
- Initial Stage-0 C11 Clack compiler, MIR borrow/linearity/contract prover, CAS cache, and portable stdlib.
