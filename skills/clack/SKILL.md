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
clack test --contracts .        # also try every function that has requires or ensures on made input
clack test -- --schedules 300  # tests marked #[test(simulated)]: 300 interleavings of their threads
clack bench --save before      # then: clack bench --compare before
clack lsp                      # language server for editors, over standard input and output
clack build --target wasm32-unknown-unknown --emit-loader app.mjs   # WebAssembly and its JavaScript
clack verify --strict --emit-evidence out.clack-evidence.json .
clack verify --emit-antt antt_out/ .   # export MIR contracts to AnTT proof skeletons
clack fmt [--check] src/main.cl  # canonical deterministic formatter
clack doctor --json              # verify toolchain, targets, cache footprint
clack cache stats | gc           # inspect or prune global CAS
clack migrate path/to/file.rs    # Rust/Rattle migration analyzer
clack add args                   # use a package; also remove, update, install, tree, outdated, search, vendor, publish
```

## `std::fs::replace_once`, `read_range`, `String::replace_once`, `run_timeout_stdin`

- `std::fs::replace_once(path, old, new) -> Result<(), String>` atomically replaces one exact occurrence in a file (preserving permissions) and fails cleanly with line numbers if 0 or >1 matches exist.
- `text.replace_once(old, new) -> String` replaces the first occurrence in a `String`.
- `std::fs::read_range(path, offset, max_bytes) -> Result<Vec<u8>, String>` reads a byte slice from a file without spawning `head`/`tail`.
- `std::process::run_timeout_stdin(program, args, cwd, timeout_ms, stdin) -> ClackCmdOutput` runs a child process with stdin piped directly (no temp files or `/bin/sh`).

## `std::gpu` (Metal GPU acceleration with automatic CPU fallback)

- Demand-linked (`clack_gpu.c` is only linked into binaries that call `std::gpu::*` or pass `--gpu` / `[build] gpu = true`). Zero non-system link dependencies on macOS (`dlopen` Metal/MPS).
- `std::gpu::available() -> bool`, `device_name() -> String`, `why_not() -> String`, `last_device() -> String`, `last_error() -> String`.
- `std::gpu::matmul_f32(a, b, m, k, n) -> Vec<f32>` (auto cost model: MPS GPU for large GEMM, Accelerate/CPU fallback for small sizes or when GPU unavailable; `CLACK_GPU=0|1|auto` overrides); `std::gpu::matmul_f32_on(a, b, m, k, n, mode) -> Result<Vec<f32>, String>` (`"auto"`/`"gpu"`/`"cpu"`).
- Resident unified-memory buffers & custom MSL compute kernels: `buf_new`, `buf_from_f32`, `buf_from_bytes`, `buf_len`, `buf_read_f32`, `buf_write_f32`, `buf_read_bytes`, `buf_write_bytes`, `buf_free`, `matmul_buf_f32`, `kernel_compile`, `kernel_dispatch`, `kernel_dispatch_2d`, `kernel_free`. Note: custom Metal shader code runs outside Clack's compile-time memory-safety proofs.
- Pass `--gpu` to `clack build`/`clack run` (or `gpu = true` under `[build]` in `clack.toml`) to also route `std::ml::matmul_f32` through the GPU runtime.

## `std::fs::read_dir` has two forms

- Clack's own (the default): `Result<Vec<String>, String>`, the names in the folder.
- Rust's, in a file that names something only Rust's library has (`use std::path::Path;`, `std::collections::HashMap`) or says `#![rust_std]`: `Result<ReadDir, io::Error>`, which yields `Result<DirEntry, io::Error>`. Use `entry?.file_name().to_string_lossy()` for the name.

## Syntax & Idioms

- **Primitives**: `bool`, `i8`, `i16`, `i32`, `i64`, `isize`, `u8`, `u16`, `u32`, `u64`, `usize`, `f32`, `f64`, `char`, `()`. Decimal arithmetic rounds after each step, as in Rust; `a.mul_add(b, c)` rounds once
- **Core types**: `String`, `Vec<T>`, `Map<String, V>`, `Option<T>`, `Result<T, E>`, `Json`
- **Everyday forms**: `if let`, `while let`, `let Some(x) = o else { return; };`, `for (i, x) in v.iter().enumerate()`, `for (k, v) in &map`, `for c in s.chars()`, `&s[1..]`, `v[..3]`, `b'a'`, `{:?}` of any value, `{:>8}`, `{:#x}`, `{:>w$.2}`, `struct P(i64, i64)`, `P { x: 1, ..other }`, and items inside a function. Patterns are those of Rust (structs, nesting, `|`, `@`, `ref`, `[first, .., last]`, guards, `matches!`), with `if let` chains, labelled loops and `break value`.
- **Closures and iterator chains** as in Rust, written out as plain loops: `v.iter().filter(|x| **x > 2).map(|x| x * 2).collect::<Vec<_>>()`, `o.map(|x| ..)`, `r.map_err(|e| ..)?`, `v.sort_by(|a, b| b.cmp(a))`, `let mut it = v.iter(); it.next()`, and functions with `f: impl Fn(i64) -> i64` or `f: &dyn Fn(..)`. A closure that is only called costs nothing; one that is kept is a value: `Box<dyn Fn(..)>` in a struct or list, `-> impl Fn(..)`, `fn(A) -> B`, `std::thread::spawn(move || ..).join()`, or `&dyn Fn` in a function that calls itself. A chain with a name is worked out where it gets the name.
- **async and tasks**: `async fn` and `.await` are ordinary blocking code; `task::spawn(work(x))` or `task::spawn(async move { .. })` gives a `JoinHandle<T>` (`.await`, `.abort()`); `task::timeout(ms, op)`, `join!`, `select!`. Channels of any type: `use std::task::{mpsc, oneshot, broadcast, watch, Semaphore};` with tokio's methods (`mpsc::channel::<T>(n)`, `tx.send(v).await`, `rx.recv().await`); errors are texts. A panic in a task is an `Err` at its `.await`. Sleeping is `std::time::sleep_ms`. HTTP with limits and error kinds: `http::send(method, url, headers_json, body, options_json)`. Differences from tokio: `docs/async.md`.
- **As in Rust**: `macro_rules!`, `#[cfg]`/`cfg!` (`--features a,b`, `[features] default`), `b"..."`, `env!`, `concat!`, `include_str!`, `write!`, `#[ignore]`, `#[should_panic]`, `#[path]`. No `thread_local!` or `include!`.
- **Type parameters and traits** as in Rust: `struct Stack<T>`, `impl<T: Clone> ..`, `where`, `const N: usize`, associated types and constants, default methods, `impl Trait`, `&dyn Trait`, `Box<dyn Trait>`, operators, `Drop`, `Deref`, `Index`, `From`/`?`. `ensures` is proved for each type a function is used with; `verify --strict` refuses the promise of a generic function that nothing uses. Contracts in a trait are not carried over to its impls. A function cannot be kept in a struct or a list.
- **Packages**: `clack add NAME` writes `clack.toml` and `clack.lock`; call them as `name::function(..)`. Look with `clack search WORDS` before writing an argument parser, CSV, TOML, glob or version code. Details: `docs/packages.md`.
- **C and the system**: `clack add libc` has the C library under the names of Rust's `libc`. `#[cfg(target_os = "macos")]` leaves items out elsewhere. `#[link_name("sym")]` on an `extern "C"` declaration passes `&str`, `&Vec<u8>` and `fn(..)` callbacks as C does; calls need `unsafe`. `*const T` and `*mut T` are addresses that only C follows: `ptr::null_mut()`, `p.is_null()`, and `v.as_mut_ptr()` or `&mut x as *mut T` right in the argument of a C function; no `*p`.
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
  `#[requires(e)]` and `#[ensures(e)]` before the function mean the same.
- **Panics**: one line, `file:line: panic: reason` (`<eval>:line` for `clack -e`), and exit status 134 without a crash report. `CLACK_BACKTRACE=1` prints the calls before it; `CLACK_ABORT_ON_PANIC=1` ends with `abort()` for a debugger.
- **Effects**: `#[total]`, `#[never_panics]`, `#[pure]`, `#[unconfined]`
- **Linearity**: `#[linear]` structs MUST be consumed exactly once on every path (`CL4001`/`CL4002`). Normal structs are affine (`Drop`) by default unless `#![strict_linear]` is active.
- **Path-sensitive borrows**: Returning a borrow in one branch of `if`/`match` does not block borrowing in sibling branches.
- **Contract safety rules**:
  - A `const` in a pattern stands for its value, as in Rust, also one of a type (`Code::OK`) or one that is worked out. It cannot be a name for `@` (`CL5001`).
  - Never reference `.new` inside `requires { ... }` (`CL5002`).
  - Every `extern "C"` declaration must carry `#[axiom]` (`CL5003`).
- **Batteries-included modular stdlib** (compiled once & demand-linked from global CAS — zero bloat when unused):
  - `std::io`, `std::fs` (incl. `append_str`, zero-copy `mmap_open`/`mmap_read_f32`/`mmap_read_f16_as_f32`/`mmap_read_bf16_as_f32`/`mmap_advise`/`mmap_lock`), `std::path`, `std::env`, `std::process` (incl. `run_batch`, `pipe_*`), `std::term`
  - `std::http` (TLS/SSE), `std::net` (TCP/Unix), `std::thread` (incl. `available_parallelism`, `set_affinity`), `std::sync` (mutexes, channels, C11 `atomic_*` with explicit Relaxed..SeqCst ordering), `std::ipc` (`shm_*`)
  - `std::ml` (`f16`/`bf16`/`fp8_e4m3`/`fp8_e5m2`, NEON/AVX2 SIMD `dot_f32`, `dot_f64`, `dot_i8`, `dot_q8_f32`, `dequant_i8_f32`, `dequant_q4_f32`, `matmul_f32`, `softmax_f32`, `rmsnorm_f32`, `gelu_f32`, `silu_f32`) & `std::float` (`set_flush_denormals`/`get_flush_denormals`)
  - **Typed JSON** is `serde` and `serde_json` as in Rust, built in: `#[derive(Serialize, Deserialize)]`, `#[serde(rename_all = "camelCase", default, skip_serializing_if = "Option::is_none", tag = "kind", flatten, with = "module", ..)]`, `serde_json::{from_str, from_slice, from_value, to_string, to_string_pretty, to_vec, to_value, json, Value, Map, Error}`, `v["a"][0]`, `v.get("a")`, `v.pointer("/a/0")`, `T: Serialize`, `T: DeserializeOwned`. Not there: reading into a `&str`, `to_writer`, `from_reader`, `Error::custom`
  - `std::json` (RFC 8259 + RFC 8785), `std::crypto::sha256` (FIPS 180-4), `std::encoding::{hex, base64}`, `std::time`, `std::math` (`exp`, `log`, `tanh`, `erf`, `erfc`, `fma`, `isfinite`, `isnan`, etc.), `std::regex`, `std::unicode`
  - Rust's own names also work, with Rust's meaning: `std::{path, fs, io, process, env, time, sync, rc, cell, collections, net, os::unix::net, mem, cmp, borrow}` and the methods of `String`, `char`, `Vec`, `Option`, `Result` and numbers. Closures, chains, `collect`, `Rc<dyn Trait>` and typed JSON work on all of it. An existing `Rc<T>` cannot become an `Rc<dyn Trait>`, and `thread::scope` is missing; parts of texts and lists are copies; see `docs/guide.md`
  - `Map<String, V>` uses OS-entropy-seeded SipHash-2-4 (O(1), HashDoS-proof, insertion-order preserved)
  - Verified shared libraries (`clack build --release --strict --crate-type cdylib`) preserve full contracts & evidence for Python/C/GPU FFI; `#![forbid(unsafe_code)]` enforced (`CL3105`); Trojan Source bidi Unicode rejected (`CL1002`)

## Fast Eval, Regex, Direct SSE, Walk & Timed Channels (0.12.0+)

- `clack -e` runs via `clack-host` on macOS Apple Silicon (~26 ms cold) and defaults unconstrained `serde_json::from_str(...)` to `serde_json::Value`.
- `std::regex::find(pat, text) -> Option<String>`, `find_all(pat, text) -> Vec<String>`, `captures(pat, text) -> Option<Vec<String>>` (linear-time, ReDoS-safe).
- `std::http::sse_next_event(stream) -> Option<(String, String)>` and `sse_next_data(stream) -> Option<String>` decode SSE without a JSON wrapper.
- `std::sync::channel_recv_timeout(ch, ms) -> Option<String>` blocks up to `ms` milliseconds without polling.
- `std::fs::walk(dir) -> Result<Vec<String>, String>` returns a sorted recursive walk (never follows symlinks, bounded depth/count).
- `std::process::sh(cmd) -> ClackCmdOutput` runs a shell command and returns stdout/stderr/code (trusted commands only; use `std::process::run` for untrusted arguments).
