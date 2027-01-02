# Changelog

## v0.12.1 (2027-01-02)

- **Codegen (`clack_fast_*` recursive `&Vec<T>` specialization):** Skip re-evaluating hoisted `&Vec<T>` parameters on direct recursive self-calls (fixing undeclared `p_*` errors in release builds) and save/emit `cl_leaving`, `cl_panic_at`, and hoisted top declarations inside specialized helpers.
- **Codegen (fixed `[u8; N]` byte intrinsics):** Support stack-allocated `[u8; N]` and `&[u8; N]` arguments directly in `BYTES` intrinsics (`std::crypto::sha256::hex`, `std::encoding::hex::encode`, `std::encoding::base64::encode`).
- **Strict C11 Linux portability (`compiler/verify.c`):** Replace `strdup` with portable `malloc`+`memcpy` so Clack compiles cleanly under strict `-std=c11` on Linux GCC without extra feature-test macros.

## v0.12.0 (2027-01-02)

### Added
- **macOS Apple Silicon fast in-memory runner (`clack-host`):** companion `MAP_JIT` Mach-O loader (with `com.apple.security.cs.allow-jit` isolated strictly to `clack-host`, out-of-band ready-pipe fallback, and runtime ABI verification) cuts cold `clack -e` / ephemeral `clack run` latency from ~230 ms to ~26 ms (**~8.7× faster**) by eliminating per-snippet macOS first-exec scans.
- **Expanded `std::regex` API:** added linear-time bounded PikeVM `std::regex::find`, `std::regex::find_all`, and `std::regex::captures`, plus clearer diagnostics when `Regex::new` is attempted.
- **Zero-envelope SSE decoding:** added `std::http::sse_next_event` (returns `Option<(String, String)>`) and `std::http::sse_next_data` with full UTF-8 sanitization, eliminating JSON-envelope double-parsing (**~10.5× faster** SSE decoding).
- **Timed channel receive:** added `std::sync::channel_recv_timeout(ch, ms)` to wait without polling loops (wired into simulated tests and LSP).
- **Agentic scripting & filesystem ergonomics:** added `std::fs::walk(dir)` (deterministic sorted recursive walk using POSIX `openat`/`O_NOFOLLOW`, bounded depth/entry limits), `std::process::sh(cmd)` (returns `ClackCmdOutput`; for trusted commands only — use `std::process::run` for untrusted arguments), and automatic `serde_json::Value` defaulting for unconstrained `serde_json::from_str` in `clack -e` eval mode.

### Performance
- **Standard library collections (`runtime/clack_std.cl`):** replaced `BTreeMap`/`BTreeSet` with an arena-backed `B=16` B-Tree (**4–8× faster** at N=10,000), `VecDeque` with a power-of-2 ring buffer (**607×–846× faster** on front push/pop at N=50,000), and upgraded `HashMap`/`HashSet`/`DefaultHasher` (**2.5–4.6× faster** pre-sized inserts).
- **Regex engine (`runtime/clack_rt.c`):** added per-thread bounded LRU compiled-pattern cache, lazy DFA matching with literal `memchr` prefilter, and single-pass forward `replace_all` (**13×–1,175× faster** on repeated patterns and log scans while preserving linear-time ReDoS immunity).
- **HTTP connection pooling (`runtime/clack_http.c`):** added `CURLSH` TLS/DNS sharing and a bounded thread-safe idle handle pool with strict `curl_easy_reset()` + `CURLOPT_SHARE` detachment isolation (**3×–4.4× faster** on loopback HTTP, avoiding repeated TCP/TLS handshakes).
- **Typed `serde_json` & copy-on-write `Json` (`compiler/json_glue.h`, `runtime/clack_rt.c`):** inline buffered JSON writer with pre-escaped struct field prefixes and SIMD/SWAR string scan (**3.7× faster** typed `to_string`, **1.6× faster** typed `from_str`, **1.45× faster** WASM `json_ndjson`), plus thread-safe copy-on-write shared arenas for large `Json` subtree reads (**285× faster** on 825 KB transcripts).
- **Stack-allocated fixed-size arrays `[T; N]` & codegen (`compiler/codegen_c.c`):** bounded Copy fixed-size arrays lower to stack value structs with zero heap allocation (**~3× faster** WASM `blake3`), plus 64×64 L1-tiled `matmul` (**1.42× faster**), zero-copy owned `Map` iteration, and hoisted recursive `&Vec<T>` helpers.
- **Compiler & verifier speed (`compiler/verify.c`, `driver.c`, `cas.c`, `mir.c`, `stdlib_sema.h`):** hash-indexed parallel per-function verification (TSan-verified, byte-identical evidence JSON), per-unit CAS object cache (`obj-*`) with LPT work-stealing scheduling, O(1) `std_token` hash index, and zero-cost `Seen` initialization (**~1.3× faster** cold and **~2×–4× faster** incremental large builds).
- **Runtime & concurrency (`runtime/clack_thread.c`, `clack_rt.c`, `clack_wasm.c`):** fast-path uncontended channels with power-of-2 ring masking, in-thread `_setjmp` `panic::catch_unwind` (**56× faster**), buffered `clack_io_read_line` (**10× faster**), SIMD ASCII `to_lower`/`to_upper` (**12× faster**), pre-sized `str::join`, x86_64 SHA-NI hardware crypto support, and WASM SIMD128 byte scanning.

### Assurance & Fixes
- **Stronger static contract verifier (`compiler/verify.c`):** added sound 128-bit range tracking for `usize`, `isize`, and `u64`, bitwise `&`/`>>` range transfer, symbolic `Vec`/slice/string `.len()` tracking with sound mutation invalidation, and wired statically proved shift elision — doubling statically proved obligations on real multi-file apps (e.g., 678 → 1,388 on Gauss, including 235 proved bounds checks) while keeping `unknown` never proved.
- **Fixed `#[serde(flatten)]` on `HashMap`:** now serializes map entries instead of internal struct fields.

## v0.11.0 (2027-01-02)

### Added
- **Demand-linked Metal GPU acceleration (`std::gpu`, `--gpu`, `[build] gpu = true`):** pure-C11 Metal/MPS runtime (`runtime/clack_gpu.c`) loaded lazily via `dlopen` on macOS Apple Silicon (zero non-system Mach-O link dependencies, zero symbols in non-GPU binaries, clean automatic CPU fallback on Linux/Windows/WASM or when `CLACK_GPU=0`). Includes `std::gpu::available`, `device_name`, `why_not`, `last_device`, `last_error`, `matmul_f32` (cost-model auto dispatch with MPS GPU for large GEMMs — up to 5.2× copy-included / 7.7× resident over Accelerate on M5 Max — and Accelerate/CPU fallback for small sizes), `matmul_f32_on`, resident unified-memory buffers (`buf_new`, `buf_from_f32`, `buf_from_bytes`, `buf_len`, `buf_read_f32`, `buf_write_f32`, `buf_read_bytes`, `buf_write_bytes`, `buf_free`, `matmul_buf_f32`), and custom Metal compute kernels (`kernel_compile`, `kernel_dispatch`, `kernel_dispatch_2d`, `kernel_free`).
- **Accelerate BLAS fast path in `std::ml::matmul_f32` (`runtime/clack_ml.c`):** lazily loads macOS Accelerate `cblas_sgemm` via `dlopen` for large matrix multiplies while preserving zero extra link dependencies and exact fallback on non-macOS targets.
- **Native Clack-first runtime primitives:** added `String::replace_once(old, new)` (`runtime/clack_methods.cl`), `std::fs::read_range(path, offset, max_bytes)` (`runtime/clack_rt.c`), and `std::process::run_timeout_stdin(program, args, cwd, timeout_ms, stdin)` (`runtime/clack_rt.c`, `runtime/clack_win_rt.h`).

### Improved
- **Actionable diagnostics (`compiler/sema.c`, `compiler/diag.c`):** bare calls to `replace_once`, `read_to_string`/`read_bytes`/`read_range`/`write_atomic`/`read_dir`/`read_dir_names`, and macros (`println`, `eprintln`, `print`, `eprint`, `format`, `panic`, `vec`) without `!` now emit concrete hints.
- **Higher loopback TCP accept backlog (`runtime/clack_net.c`):** raised `listen()` backlog from 64 to 128 for high-concurrency local servers.

## v0.10.13 (2027-01-01)

### Fixed
- **Prevent use-after-free in view-returning calls (`compiler/codegen_c.c`):** when a function returns text views (`clack_only_views(fn->texts)`) and a later argument is non-`still` or mutably borrows another place, `user_call` snapshots borrowed managed receivers and arguments (`&str`, `&String`, `&self`) into untracked descriptors (`cap = 0`) at their evaluation position instead of cloning and freeing temporary heap copies — fixing silent memory corruption in `splitn`/`rsplitn`, `strip_prefix`, `split_once`, and user/generic functions returning `&str` while preserving left-to-right evaluation order and `Json` protective copies.
- **Exclude unsafe view-returning functions from `gives_views` (`compiler/views.h`):** functions with `ensures` contracts, more than 32 parameters, or parameters reaching `Json` (interior mutability) now return owned text copies instead of borrowed views into dropped parameters or mutated `Json` storage.

## v0.10.12 (2026-12-29)

### Added
- **`std::fs::replace_once(path, old, new)`:** atomically replaces one exact occurrence in a file while preserving POSIX file permissions, returning actionable errors with line numbers when 0 (including nearest first-line hint) or multiple matches exist.

### Fixed
- **Stdout ordering before `eprint!`/`eprintln!` and panics (`runtime/clack_rt.c`):** flush `stdout` safely (respecting the `ftrylockfile` guard on POSIX) before writing to `stderr`, panicking, or exiting on fatal errors so captured `2>&1` output never prints stderr or panic lines ahead of earlier `println!` text.
- **`clack -e` shell-quote diagnostics (`compiler/driver.c`, `compiler/diag.c`):** syntax and undefined-name errors (`CL1001`, `CL2001`, `CL3005`, `CL3009`) on inline `clack -e '...'` arguments now suggest `clack -e - <<'CL'` when shell quoting may have stripped quotes or escapes.
- **Rust std `DirEntry` / `ReadDir` trait-bound diagnostics (`compiler/codegen_c.c`, `compiler/generic.c`):** `CL3003` trait-bound errors (such as `AsRef<OsStr>` on `Result<DirEntry, Error>`) now attach the `std::fs::read_dir_names(...)` hint.
- **`?` error message in `clack -e` and `fn main()` (`compiler/codegen_c.c`, `compiler/messages.h`, `runtime/clack_rt.h`):** propagating an `Err` with `?` outside a `Result`-returning function now panics with ``operator `?` on an `Err` value`` instead of misleadingly naming `Result::unwrap()`.
- **Raw string early-end diagnostics (`compiler/lexer.c`):** broaden trailing-character detection (`#`, `$`, `@`, `` ` ``, `~`) after `"#` and clarify the primary `CL1001` message when a raw string likely ended early.

## v0.10.11 (2026-12-29)

### Added
- **`std::http::sse_headers(stream)`:** returns captured SSE response headers as lowercase-keyed JSON (`"{}"` on closed/invalid handles) across both POSIX and Windows HTTP runtimes, with UTF-8 sanitization so malformed header bytes never corrupt JSON parsing.

### Fixed
- **Inferred-owner use-after-drop (`CL4003`):** dropping an inferred owning local (`std::env::args()`, cloned elements, `Json`, `ClackHttpResponse` / `ClackCmdOutput` string fields) via `drop`, `mem::drop`, `std::mem::drop`, or `core::mem::drop` now consistently rejects subsequent use with `CL4003`, while scalar copies (`status`, `code`, `ok`) remain Copy across all four spellings.
- **SSE idle read timeout:** `std::http::sse_next` now uses `poll()` / `WSAPoll()` with an explicit idle timeout instead of blocking indefinitely on silent/half-open streams.
- **Stage-0 compiler build (`build.sh`):** uses atomic rename for output binary swap and clean temporary staging so concurrent invocations cannot hit partial binaries or macOS code-signature kills.
- **Diagnostics (`tests/trust/test_mistakes.sh`):** added regressions for qualified `drop`, shadowed local `drop`, inferred-owner use-after-drop, and non-UTF-8 HTTP/SSE response header sanitization.

## v0.10.10 (2026-12-28)

### Changed
- **Panics end with status 134 without `SIGABRT`:** macOS no longer writes a crash report for each one. `CLACK_ABORT_ON_PANIC=1` brings `abort()` back, and a program that handles `SIGABRT` still gets it. Whoever starts a Clack program now sees an exit code of 134, not a signal. Windows and WebAssembly are as before.
- **The backtrace is asked for:** `CLACK_BACKTRACE=1` prints it, before the message, so that the reason is always the last thing to be seen. It names the functions that called, not the ones that happen to follow them, and begins with the one that panicked, not with the runtime's checks. Linux with glibc has names now, too, unless the program was built with `--strip`. As before, there is no backtrace with musl, on Windows or in WebAssembly.
- **`clack -e` is `<eval>` in messages:** `<eval>:2:` in place of the path of a file in the cache, in compiler messages (`--json`, too) and panics.

### Added
- **Fixes that `clack check --fix` applies:** the `!` of `println(..)`, `panic(..)`, `assert(..)` and the like, `let mut` where the `let` is without it (`CL3008`, which now names that line), and `use` for `import`.
- **A warning (`CL3015`) for a function that only calls itself.**

### Fixed
- **False `CL4005` on parts of an unwrapped text:** `let s = f().unwrap();`, with `?`, `expect`, `unwrap_or..`, `ok()`, `map_err(..)` or a pattern, of a function of the program or the library; `current_dir()`, `home_dir()` and `canonicalize(..)`, with or without `unwrap()`; an element of `args()` or `read_dir(..)`; and what `replace`, `to_uppercase`, `clone` or `+` makes of one: `s.as_str()`, `s.lines()`, `s.split(..)`, `&s[..n]` in an `if` or a `match`, and `rest = &rest[n..]` in a loop are accepted without a type on `s`. Such parts are now lent, not copied.
- **Use after `drop`:** `let b = a.as_str(); drop(a);` and then `b` was accepted, and read freed memory, where `a` came out of the library without a type written: `current_dir()`, `args()` and the like. The same goes for `as_bytes()`, `bytes()`, and `first()`, `last()` and `get(i)` of such a list, also with `.unwrap()`; for `bytes()` with a type written, too. It is refused (`CL4004`).
- **Clearer messages:** a name the library does not have says so, with what to use for `regex::Regex` and reading standard input, or what its module has. `read_dir(..).unwrap().flatten()` is one error, not three. Untyped `serde_json::from_str` shows `let v: serde_json::Value`. `.display()` on a path says that it is a `String` already. Only the first lexer error of a line is reported; a raw string that ended at a `"#` in its text, and `\x27` left over from a shell, are named as such.
- **`make install` replaces the installed files in one step,** so macOS does not end the new `clack` with exit 137.
- **`std::fs::copy` shares blocks:** a copy to a new file on APFS is now a clone, and on Linux file systems with reflinks (Btrfs, XFS) every copy shares its blocks. Before, each copy took the full size on disk again. As in Rust on macOS, a clone keeps the modification time of the original. Other file systems and existing macOS targets get a plain copy as before.

## v0.10.9 (2026-12-28)

### Added
- **`std::fs::read_dir_names(path)`:** stable names-only directory listing (`Result<Vec<String>, String>`) that always returns filenames even when Rust `std` mode (`std::path::Path` / `#![rust_std]`) is active in the same file.
- **Stdin eval (`clack -e -` / `clack eval -`):** read inline snippet or whole-program source from stdin so multiline and quote-heavy scripts work cleanly with heredocs without shell-escaping hazards.

### Fixed
- **Eval leading inner attributes:** `clack -e` / `clack eval` now hoists leading `#![...]` attributes (such as `#![rust_std]`) above the synthetic `fn main()`, preserving line numbers instead of failing with `CL2001`.
- **Extra positional arguments in `clack -e`:** reject unexpected positional arguments after `-e <code>` with exit 2 and `--` guidance instead of silently dropping them.
- **Unresolved identifier masking (`CL3005`):** restrict speculative char-predicate closure rewriting in `compiler/generic.c` to text methods that actually take a char predicate so unresolved identifiers like `out.push(n)` report `CL3005` instead of a spurious `CL3003` closure error.
- **Clearer diagnostics:** include public function names and expected/actual counts in `CL3006` arity errors, promote `println!(...)` macro hints to the primary error, expand Rust-std `read_dir` mode hints to suggest `std::fs::read_dir_names(...)` and `entry?.file_name()`, suggest `--strict` on `--verify-strict`, note the `.clack-out/<name>` native default in `--help`, and distinguish missing cache roots from unreadable runtime files in `compiler/cas.c`.
- **Bundled `libc` package sync:** bumped `library/libc` to `1.0.2` and republished `packages/` so bundled package checksums match `library/libc` after the `_exit -> !` update.

## v0.10.8 (2026-12-28)

### Fixed
- **WASM LTO `clack_own` section anchor:** keep a 1-byte anchor in the `clack_own` section referenced by `run_thread` in `runtime/clack_wasm.c` so `wasm-ld --gc-sections` under `--release` (`-flto`) always synthesizes `__start_clack_own` and `__stop_clack_own` when `serde_json` or runtime sync primitives are linked into a `wasm32-unknown-unknown` module.

## v0.10.7 (2026-12-27)

### Fixed
- **Typed block tails after diverging `let` initializers:** blocks with an explicit tail expression (including monomorphized diverging closures returning `Result`/`Option`) now preserve the tail expression's type instead of overriding it with `!`, matching Rust and fixing `.and_then(...)` chains on diverging `impl FnOnce`/`&dyn Fn` mocks.
- **`libc::_exit` return type:** declared `libc::_exit(status: c_int) -> !` in `library/libc` so functions ending in `unsafe { libc::_exit(...) }` satisfy strict `-> !` divergence checks.

## v0.10.6 (2026-12-27)

### Fixed
- **`never` return checking (`-> !`):** require demonstrated divergence (`!`) for both function bodies and explicit `return` statements instead of exempting unresolved `_` expressions (such as indexing or tuple field access).
- **Short SSE idle timeouts:** `std::http::sse_open` now enforces idle deadlines before accepting late header, body, or upload activity, bounds `curl_multi_poll` by remaining idle time on libcurl platforms, and forwards WinHTTP send/receive progress notifications on Windows.
- **Cached macOS executable freshness:** refresh the retained `clack_run_<hash>` file's mtime on cache reuse so hot snippets are not evicted early by cache pruning.

## v0.10.5 (2026-12-27)

Idle-based SSE stream timeouts, ~20x faster cached macOS runs, and compiler correctness fixes.

- `std::http::sse_open` now enforces `timeout_ms` as an idle timeout reset on every received header or body chunk rather than a whole-transfer cap, while preserving connect timeouts on macOS, Linux, and Windows.
- Cached `clack run` and `clack -e` invocations on macOS now reuse a verified executable per cache key (~10 ms warm runs instead of ~205 ms), with full concurrent isolation and `clack cache gc` cleanup.
- Fixed user-defined `-> !` calls in codegen, rejected `-> !` functions that can fall through or `return` during `clack check`, kept inferred match arms open across early returns, accepted `Vec<u8>` in `fs::write`/`fs::append`, and fixed false `CL4005` rejections on owned built-in strings.
- Eliminated cascading `<err>` element method diagnostics, preserved line 1 numbering in wrapped `clack -e` snippets, and aligned cache-hit mtime refresh (5 min) with the 10-minute auto-prune grace window.

## v0.10.4 (2026-12-27)

Cache reliability, WASM eviction safety, and diagnostic polish.

- Bounded and automatic cache GC now evicts `wasm-*` runtime directories atomically, refreshes WASM runtime, native runtime (`rt-*`) and `clack test` (`tst-*`/`tsl-*`) entries on cache hits, reclaims dead `.clack-<pid>-*` scratch directories and empty cache subdirectories, and stops stamping `.clack.prune` when lock contention skips a prune pass.
- `clack_cas_used()` and WASM runtime repair now refuse symlinked directories/files and multiply hardlinked targets; `clack -e`, `clack run`, `clack test` and the LSP support `CLACK_CACHE_DIR` paths up to 4096 bytes and fail closed on unavailable cache paths.
- `include_str!` now requires a string literal path and suppresses cascading errors on missing files; `clack -e` preserves the synthetic semicolon after trailing `//` comments.

## v0.10.3 (2026-12-27)

The build cache keeps itself small.

- The cache prunes itself: above 1 GiB, a finished build removes the entries that were not used for the longest time, down to 768 MiB. It looks at most every 15 minutes, never waits for another build and leaves anything of the last 10 minutes alone. `CLACK_CACHE_MAX_BYTES` sets another limit (`512M`, `4G`), `0` turns it off.
- `clack cache gc --max-size 512M` and `--older-than 7d` keep recent entries. `clack cache gc` alone still removes them all.
- `clack cache stats` and `gc` count what `clack -e`, `clack check` and the language server keep, which they had left out: one busy machine had 21 GB there.
- The cache has a `CACHEDIR.TAG`, so backup programs can skip it.

## v0.10.2 (2026-12-26)

- `clack -e` and `clack eval` now recognize a top-level `fn main` declaration even across whitespace or comments. Quoted code, comments and longer names like `main_text` no longer stop a snippet from getting its own entry point.

## v0.10.1 (2026-12-26)

Diagnostic precision, cascading-error suppression, and missing-file check cache fix.

### Diagnostics
- A name or a method that is not there is one error now: the `match`, the chained methods and the type checks that follow it say nothing.
- A macro written without `!` (`println(..)`) and a function a library module does not have (`http::post`, `fs::write_file`) come with a suggestion.
- A note names which `std::fs::read_dir` a file gets when a method or a type does not fit it.

## v0.10.0 (2026-12-25)

Number one in all 23 of 23 cross-language benchmarks on both CPU time and hardware cycles, 16.5 KB smaller release binaries on macOS arm64, and built-in differential verification, optimizer facts, size optimization, PGO, and auto-fix diagnostics.

In the 23-program cross-language suite against Blood 0.0.23, C, Rust, Go and Swift on Apple silicon, Clack 0.10.0 is #1 in all 23 of 23 on both CPU time and hardware cycles (ahead by more than 3% in 22 of 23), while keeping every overflow check, bounds check, loop invariant and strict IEEE-754 rounding (`-ffp-contract=off`) intact.

### Faster
- **Ordered 4-row floating-point reduction unroll-and-jam** (`reduction_unroll_jam`): evaluates four rows in lockstep using paired SIMD operations while preserving exact per-row ascending `j` accumulation order and separate division/multiplication/addition; cuts `spectralnorm` to **76 ms** (3.1x faster than Rust/Blood and 3.9x faster than C, bitwise identical).
- **Guarded counting-sort & permutation scatter** (`try_counting_scatter`): recognizes consecutive zero -> histogram -> exclusive scan -> stable scatter pipelines on disjoint lists, detects bijections at run time while retaining histogram key bounds checks, and cuts `radix` to **109 ms** (10% faster than unchecked C and 17% faster than Blood).
- **Small range-proven permutation reversal packing** (`packed_reversals`): uses packed SIMD byte permutations when element ranges and lengths are proved at run time, cutting `fannkuch` to **87 ms** (28% faster than Blood and 33% faster than C).
- **Linear strict-verification lookup** in `generic.c` replacing quadratic scans over MIR functions.

### Smaller
- **Zero-initialized heap and lock globals** in `runtime/clack_rt.c`: removes the 24-byte `__DATA,__data` section that previously cost a full 16,384-byte Mach-O page in every macOS arm64 binary — shrinking 15 of 23 benchmark binaries to **34.5–35.7 KB** (matching C's 33 KB).
- **Leaner runtime & linkers**: extracted `json_clone_leaf()`, separated panic allocation from the custom heap slow path, removed JSON header parsing from headerless HTTP GET, deduplicated relocation-free literal atoms (`O_LIT4/8/16`) and live `libcurl` imports in `macho.c`, tightened dynamic tables and CIE interning in `elf.c`, fixed identifier-aware runtime module detection in `cas.c`, deduplicated shared standard-library pointer tables in the compiler (-42 KB `__DATA_CONST`), and stripped local symbols in release builds.
- **`clack build --release --opt-size`**: compiles both user code and a dedicated CAS-cached runtime with `-Oz`/`-Os` (`/O1` on MSVC) while disabling aggressive unrolling and code duplication (shrinking `json` to **53.8 KB**, 38% smaller than 0.9.1).

### New tooling
- **`clack run --diff-opt [--json]`**: differential soundness oracle compiling the same program unoptimized (`-O0`, loop transforms off) and optimized (`-O3`, loop transforms on) under identical release semantics, replaying stdin/args and comparing stdout, stderr, exit status and signals byte-for-byte.
- **`clack build --emit-facts [PATH]`**: writes a machine-readable JSON report of per-function generated C sizes, optimization passes applied/refused, proof counts, runtime modules and output size.
- **`clack check --fix [--dry-run] [--json]`**: applies unambiguous diagnostic fixes (`applies: true` in JSON diagnostics) atomically while skipping manual suggestions (`applies: false`).
- **`clack build --release --pgo-train [-- args]` and `--pgo-use <profile>`**: native Clang profile-guided optimization with `llvm-profdata` merge and CAS-hashed profile keys.
- **`CLACK_VERIFY_OPTS=1`**: self-verifying pass gate checking that rejected codegen optimizations never mutate output buffers.

## v0.9.1 (2026-12-25)

Faster release code across loops, sorting, matrix math, dynamic programming, maps and decimal arithmetic, with every overflow check, bounds check, loop invariant and IEEE-754 rounding step preserved.

In the 23-program cross-language suite against Blood 0.0.23, C, Rust, Go and Swift on Apple silicon, Clack 0.9.1 is the fastest in 20, level within 3% in 2 more, and beats Blood in all 23. On hardware cycles it is first in 22 and within 0.4% of unchecked C in the 23rd.

### Faster
- **`restrict` on hoisted list pointers** in safe functions (skipped whenever a function is `unsafe` or contains an `unsafe` block), letting the C compiler assume non-overlapping lists as the borrow checker proves.
- **Segmented cache-blocked sieves** (`while i * i <= n { if v[i] { let mut j = i * i; while j <= n { v[j] = false; j += i; } } i += 1; }`): tiles writes above `isqrt(n)` into 256 KiB blocks, cutting the prime sieve to a third of its previous time.
- **Bi-directional branchless merge** for consecutive merge loops on primitive integer lists once both halves are verified sorted at run time, cutting hand-written merge sort by ~30% and beating C and Blood.
- **4-lane lockstep execution** for counted `for` loops wrapping a pure bounded scalar `while` loop, more than doubling Mandelbrot throughput while keeping strict per-step IEEE-754 rounding (`-ffp-contract=off`).
- **Small-N (2..8) triangular pairwise loop fission** for `&mut Vec<PlainStruct>` loops with `sqrt`, keeping elements in registers and vectorizing the `sqrt`/division pass without FMA contraction; Clack now beats C on `nbody`.
- **4-row matrix unroll-and-jam** (`c[i*sc+j] += s * b[k*sb+j]`) with exact `k = 0..nk` rounding order and overflow-safe bounds and non-aliasing guards.
- **2-row DP copy-to-swap** replaces trailing row copies with O(1) `ClackVec` header swaps plus one final `memcpy`.
- **8-wide tree exclusive prefix-sum** with a single bitwise overflow guard falling back to exact checked scalar addition, plus zeroed-list histogram `+1`, duplicate bounds-check elimination, dual-cursor `while` hoisting, affine index hoisting (`v[base + j]`), and nested insertion-loop hoisting.
- **Stack-formatted integer map keys** for temporary `format!("{}", n)` lookups/inserts and direct entry lookup in `ClackMap`.

## v0.9.0 (2026-12-25)

Clack makes programs for Windows, runs on Linux on x86-64 and with musl, and has faster loops.

**Loops over lists are faster, with every check that can fail still made.** The [benchmark of the Rattle project](docs/RATTLE_COMPARISON.md) that sorts a million pixels takes 15 to 19% fewer cycles than with 0.8.0, the radix sort of Clack's own suite 4%.

### New
- **Programs for Windows on x86-64.** `clack build --target x86_64-pc-windows-gnu` makes a `.exe` that needs no other files, on a Mac or Linux with mingw-w64. Files, paths, processes, threads, tasks, sockets, the console and `std::http` answer as Rust's do on Windows. 781 test programs run on Windows 11 for Arm, which translates them, and in Wine. [How to](docs/guide.md#programs-for-windows-and-linux)
- **`clack.exe`** builds, runs and tests programs on Windows with a GCC that uses UCRT, and downloads packages. The language server does not run there.
- **Keys for one system in `clack.toml`:** `macos_`, `linux_` or `windows_` before `c_sources`, `c_flags`, `link_libs`, `pkg_config` and `frameworks`.
- `CLACK_RUNNER` starts programs that are built for another system, for `clack run` and `clack test`.
- `datetime` 1.0.1 and `codec` 1.0.1 work on Windows. `libc` 1.0.1 is empty there, so a program for every system may name it.

### Faster
- An element that was read is not read again as long as nothing has written to its list: `rows[pos[k]] = x; pos[k] += 1;` looks at `pos[k]` once. The borrow checker knows that `rows` and `pos` are two lists; a C compiler has to assume that they may overlap.
- `while i < end { ..; i += 1; }` asks once, before the loop, whether everything it looks at is inside the list, as `for` did already. So does a loop that counts down, and one with a second counter that goes along.
- Where a list is and how long it is are read once for a loop that only looks into it.
- `v[(x >> 34) as usize]` is checked in one step less.
- **`clack test` after an edit compiles only what the tests that are left can reach**, and so does `clack test -- name`. With one test left of 100, in 10,000 lines, that takes 0.11 s of processor time instead of 1.1 s; with one of 1,000, in 100,000 lines, 1.2 s instead of 15.6 s.
- Test programs are linked by Clack itself again. In 0.8.0 the C compiler ran twice for each, and the system's linker made it. A first `clack test` takes 45% less processor time.
- `clack check` of 100,000 lines from nothing takes 1.0 s instead of 1.6 s.

### Fixed
- **`let part: String = s.trim_ascii();` could read freed memory once `s` had changed**, and so could any method of a `String` or a list, from the library or from a trait, that gives a `&str` where a `String` is kept: in a field, a list, an argument or what a function gives back. A copy is made there now, as for `s.trim()`, a function and a method of a struct. So it is for a `&str` in an option, a tuple, a list or a result: `let part: Option<String> = s.strip_prefix("a");`. `.to_string()` was always right. 0.7.1 had this too.
- The borrow checker refused to change `s` after such a call.
- A program that handles SIGPIPE itself was ended by `println!` when nobody read its output. This was new in 0.8.0.
- Linux with musl, such as Alpine: 0.8.0 did not build there.
- **On Linux on x86-64, `String::from_utf8`, `CStr::to_str` and opening a TCP socket crashed.** arm64 was not affected.
- On Linux on arm64, where the C compiler protects the stack, every program was linked by the system's linker, which made a first build three times as slow.
- Simulated tests that use a `Condvar` failed on Linux on x86-64 with "cannot make a condition".
- A simulated test whose failure is not repeated by the same steps is told as what it is, with what may be the reason. It said "it did not panic".
- A `wasm-ld` that is too old for WebAssembly, as that of Ubuntu 22.04, is named as the reason.
- `select!` waits for `&mut *rx`, a receiver that was lent to the function, as for `&mut rx`.
- **A program whose `main` gives back an error says which:** `Error: Os { code: 2, kind: NotFound, .. }`, as Rust's do. It ended with 1 and no word, unless the error was a text. The error has to implement `Debug`.
- `struct K();` could not be made with `K()` or `Self()`.
- `trim_ascii` and other methods of texts that are written in Clack were not found on the output of `std::process::run`, the body of an HTTP response, or `as_str()` of a `Json`.
- A program whose output fits into one buffer and goes to a pipe that nobody reads ended with 0. It ends by SIGPIPE, as one that prints more does.
- `#![cfg(..)]` at the top of a file or module left its `extern "C"` functions in.
- With `--release`, `for i in 0u128..n { v.push(..); }` with more than 2^64 rounds made too little room and wrote past the end of `v`.
- With `--release`, a panic inside a loop of `v.push(..)` that `catch_unwind` caught lost what the loop had pushed, and did not drop it.
- With `--release`, a loop could use a list as it was before when a `&mut` to it from before the loop had changed it in the same round, and the round then left the loop or let that name stand for another list: wrong values, or memory that was free already.
- With `--release`, `n += 1` that overflowed in a loop over a range panicked after the loop, not in its round: what later rounds had written was there after `catch_unwind`.
- `for i in 0..n { v.push(a[i]); }` with an n far beyond the end of `a` panics at `a[i]`, as in Rust. It ran out of memory before.

### For work on Clack
- `bench/suite/compare_release.py` runs the 23 programs of the suite built by the last release and by this one, in turns. A release cannot be built when one of them has become slower.
- New in the suite: a radix sort, in all six languages.

## v0.8.0 (2026-12-25)

Clack gets a language server, tests that make their own input, tests that try the interleavings of threads, benchmarks and WebAssembly. Programs that use maps, JSON and text are faster.

### New
- **`clack lsp`**, a language server for editors, with settings for VS Code, Neovim, Helix and Zed. It checks the whole project as you type with the compiler itself, shows types, contracts and what is proved, and has completion, rename, references and quick fixes. [Set up your editor](editors/README.md)
- **A test with parameters gets its input made.** `#[test] fn t(v: Vec<i32>)` runs on 256 lists. A failure is made smaller and comes with the command that repeats it. `clack test --contracts` does the same for every function with `requires` or `ensures`, without a test written for it.
- **Simulated tests.** `#[test(simulated)]` runs threads and tasks under a scheduler of Clack's own, with a clock that jumps: an hour of sleeps ends at once. `-- --schedules 300` tries that many interleavings, and `--schedules all` every one that matters. It shows the shortest failure step by step, and a token repeats it. With `files`, files are in memory, and `faults` lets calls for them fail on purpose.
- **`clack bench`** warms up and shows a median with its confidence and the allocations. `--save` and `--compare` run an older program and the new one in turns, `--against` any other command, and `--fail-on-regression` is for scripts.
- **WebAssembly.** `--target wasm32-unknown-unknown` makes a module of functions, `--emit-loader` the JavaScript and types that load it, and `--target wasm32-wasi` a program. [How it works](docs/wasm.md)
- **New package `model`:** model checking with shortest counterexamples, liveness, symmetry, code beside a model, and linearizability.
- `tokio::time::advance`, and `#[tokio::test(start_paused = true)]`.

[Tests and benchmarks](docs/testing.md) has the details.

### Changes you may notice
- **`clack test` does not run a test again** when it passed and nothing it can reach has changed. When none has, it compiles nothing. A test that can reach a file, the clock, the network or another process always runs. `--no-cache` runs all.
- Tests run side by side, each in a process of its own. `#[serial]` keeps one alone, and tests that take turns with a `static` `Mutex<()>` still do.
- `clack check` after an edit looks only at what the edit can have changed. The answer is the same. `--no-cache` checks everything.
- A failed `assert_eq!` shows both values, also in simulated tests.
- One text in a `Json` can have up to 4 GB, and one list four billion values.

### Faster
- Against 0.7.1, on the same 22 programs: counting words in a map takes 29% of the time, a map with two million texts 47%, splitting text 46%, reading a file line by line 52%, reading and writing JSON 52% with half the memory, building a long text 54%, and sorting texts 84%. The rest are as before.
- `format!` with texts and whole numbers makes room once and writes straight into it, also in `s.push_str(&format!(..))`.
- **A long text is no longer copied for each call that also takes a `&mut` or a `Json`.** 0.7.0 and 0.7.1 did that, and a loop over 64 KB of text could take 2.4 s instead of 0.03 s.
- JSON objects that have the same names share them.
- **Most programs are 17 to 34 KB larger than with 0.7.1**, for the faster allocator, maps and JSON: 52 KB instead of 35 KB for one that hashes data, and 103 KB instead of 53 KB for the one in the README. A one-line program is still 34 KB.
- Small blocks of memory come from Clack's own allocator, each thread with pages of its own. C code of your own that is built with the program, sanitizers and tools that watch `malloc` still get the system's. `CLACK_SYSTEM_MALLOC=1` turns it off.
- `for (k, v) in &map` copies neither keys nor values. The lines and parts of a text that was read from a file are views of it.
- `rotate_left`, `count_ones`, `leading_zeros`, `swap_bytes` and their like are a few steps instead of loops, and work for `i8`.

### Fixed
- A method with `&self`, on a value that holds a `Json`, could read a text of that `Json` after it was gone.
- `match j.get("name").as_str() { t => .. }` did not build.
- `list.as_deref().or(other)`, on a list that may be there, pointed to something already gone in a release build.
- A text that is split by an empty text ended in an endless loop.
- A generic function that calls itself with a new closure each time made the compiler run without end. It is the error CL3099 now.
- `for x in ..n` crashed the compiler in some programs, and `for x in ..` was taken without a word. Both are errors that say what to write.
- A method that its trait has with `self`, written without one, crashed the compiler after it had reported the error.
- Whether a type has references in it could be answered from an earlier question about another type.
- The clone of an array is an array of the same length, also where its type is not written.
- `trait Real<M: Model>`: the bound is asked of `M`, not of the type that implements `Real`.
- 128-bit multiplication links with clang on Linux, and packages for the Mac only say so there.
- `static NAME:Mutex<T>=Mutex::new(..)`, with no space before the `=`, is one value for the whole program. It was made anew at every use.

### Known problems
Both are rare, are in older versions too, and are fixed next:
- In a release build, `for i in 0u128..n { v.push(..) }` with an `n` above 2^64 makes too little room for the list and writes past it.
- In a release build, a panic that is caught inside a loop of `push` loses what the loop had added so far.

## v0.7.1 (2026-12-25)

**An installed Clack 0.7.0 could not build programs that use the standard library** (`std::path`, `std::time` and others): `make install` and the download left out three of its files. It worked from the source folder only. The download is now tested with a program that uses every part. Everything else is as in 0.7.0, below.

## v0.7.0 (2026-12-25)

This release reads much more Rust: closures, type parameters and traits, `async`, typed JSON, macros and the standard library under its own names. It also refuses some programs that 0.6.2 accepted and ran wrongly.

### Changes that can break your code
- **A `match` that can miss a value is refused** (`CL3004`). Tuples, numbers, text and lists were not checked, and the program stopped when no arm fitted. **Add `_` or the missing cases.**
- **A `let` whose pattern does not always fit is refused.** `let Some(x) = o;` gave an empty value when `o` was `None`.
- **`#[cfg(..)]` is obeyed.** It was read and ignored, so `#[cfg(test)]` code was part of every build. It is now part of `clack test` only.
- **`clack check` refuses names that nothing has:** `package::NAME`, `module::NAME`, `Enum::Case` and `use package::name`. Some of these failed only in `clack build` before, and an unused `use` not at all.
- **An `unsafe fn` is called in an `unsafe` block only** (`CL3103`), as in Rust. An `extern "C" fn` of your own, with a body, needs none any more.
- A field in the pattern of an enum's case that the case does not have is refused (`CL3007`). It was read and ignored.
- Paths inside an `Option`, a list, a tuple, a `Result` or a derived type are compared as paths: `Some(a/b/)` equals `Some(a/b)`.
- A write to a pipe that nobody reads gives a `BrokenPipe` error, as in Rust. It ended the program. `println!` still does, so `program | head` works as before.
- `&x as usize` is refused. It gave the value of `x`.
- `&s[a..b]` that cuts a text in the middle of a character stops the program, as in Rust. It gave a broken text.
- A call that changes a list or a map in one of its arguments while it still looks at what came out of it is refused (`CL4004`), as in Rust: `v.last().unwrap().replace("a", wipe(&mut v))`. Work out the argument before.
- `s.as_bytes()` is a `&[u8]` into the text, as in Rust, and no copy. Where a `Vec<u8>` is wanted, write `s.as_bytes().to_vec()`.
- **Numbers print as in Rust.** `{}` never has an exponent: `1e21` was `1e+21`. `{:?}` has one from `1e16` and below `1e-4`. Infinity is `inf`; it was `Infinity`. JSON is as it was.
- **`trim()`, `trim_start()`, `trim_end()` and `split_whitespace()` take away every space there is in Unicode**, as in Rust, also U+00A0 and U+3000. Before, only ASCII's. `trim_ascii()` still does that.
- **`parse_f64()` and `parse::<f64>()` read `nan`, `inf` and numbers that are too large**, as in Rust. They were errors. Check with `is_finite()` where a number comes from outside.
- `to_uppercase` and `to_lowercase` change every letter that has another case. They changed only a to z. `to_upper` and `to_lower` still do.
- HTTP connections use TLS 1.2 or newer, and an address with a control character or a space in it is refused.
- A part of a text or list (`&s[1..]`, `s.trim()`, `&v[a..b]`, `v.chunks(2)`, `v.split_at(1)`) is that part of the original, as in Rust: nothing is copied, and the original cannot be changed while the part is used.
- `v.iter_mut().max()`, `min`, `max_by`, `min_by`, `reduce` and `last` give the element itself, to be changed where it is. What was changed was a copy.
- A value with a `drop` that goes into a list, a tuple or a case is moved there. In some programs a copy went in, and what was sent through it was lost.
- `VecDeque::drain(..n)` costs what it takes, not what stays in the queue. A new list starts with the room it has in Rust.
- Comparing and sorting paths passes over what they have in common. Sorting 200,000 paths deep in one folder takes 0.20 s; it took 0.44 s.
- A long program compiled in parts can no longer wait for ever when the C compiler prints a lot.
- The tables of letters are a third of their size: a program that uses text by its characters is up to 25 KB smaller.

### Tests
- **A test program takes Rust's arguments:** `clack test -- name`, `--exact`, `--skip`, `--ignored`, `--include-ignored`, `--list` and `--nocapture`. They were ignored, and every test ran.
- A test in a module is named with its module, as in Rust: `shop::tests::adds`.
- What a failed test printed follows its `FAIL` line, and each line shows at once.
- **A program that stops says why, as in Rust.** `unwrap` and `expect` show the error, `assert_eq!` and `assert_ne!` both sides, and `assert!` what it asserts. They said `unwrap failed` and `assert_eq! failed`. A type without `Debug` is left out. `#[should_panic(expected = "..")]` and `catch_unwind` see the new texts.
- The text of `expect` is worked out before the value is looked at, as in Rust. It was ignored. `todo!`, `unimplemented!`, `unreachable!` and `panic!()` have Rust's texts, and a message in a task is no longer cut after 511 bytes.
- `debug_assert_eq!` and `debug_assert_ne!` are not in a release build, as in Rust. `debug_assert!` was not either.

### Language
- **Closures and iterator chains, as in Rust** ([guide](docs/guide.md#closures)): `v.iter().filter(|x| ..).map(|x| ..).collect()`, the closure methods of `Option`, `Result`, lists, maps and text, closures in variables, and functions that take one (`impl Fn(..)`, `&dyn Fn(..)`). The compiler writes them out as plain loops, and the borrow checker applies its rules to what they do.
- **Closures that are kept** ([guide](docs/guide.md#closures-that-are-kept)): in a `Box<dyn Fn(..)>`, a struct or a list, returned as `impl Fn(..)`, as an `fn(A) -> B`, and in functions that call themselves. A closure that is only called is still written out and costs nothing.
- **Type parameters and traits as in Rust:** on functions, structs, enums and `impl`, with bounds, `where`, `const N: usize`, associated types and constants, default methods, `impl Trait`, `&dyn Trait` and `Box<dyn Trait>`. Each is compiled once for every set of types it is used with. ([Guide](docs/guide.md#type-parameters-and-traits))
- **The traits of the language for your own types:** operators, `Drop`, `Default`, `PartialOrd`, `Ord`, `From`, `Into`, `TryFrom`, `FromStr`, `Iterator`, `Deref`, `Index` and others.
- **Patterns as in Rust:** structs (`P { a, b: x, .. }`, `P(a, b)`), patterns inside patterns, `|` at any depth, `name @ pattern`, `ref`, `ref mut`, `&x`, `[first, .., last]`, `..`, in parameters and in `for`; `matches!` with `|` and `if`.
- A function that a `static` or a `const` holds is called by its name: `HANDLER(x)`. What a static puts in the section of the initializers (`#[link_section = ".init_array"]`) runs before `main`.
- A constant in a pattern stands for its value, also inside other patterns: `Some(FIRST | SECOND)`. One that is worked out, such as `3 + 4`, is still refused.
- `if let` and `while let` chains with `&&`; labelled `break` and `continue`, labelled blocks, `break value`; lifetimes are accepted.
- A name bound by `match`, `let` or `for` through a `&` is a reference into what is there, so it can be returned or kept.
- **Iterators that are kept:** in a struct, an enum, a tuple, an option or a list, and handed on by `&mut`, under the names they have in Rust: `Peekable<Chars<'a>>`, `slice::Iter<'a, T>`, `vec::IntoIter<T>`, `Enumerate<..>` and others.
- What is made in a block that is an argument, `f(unsafe { made().part() })`, lasts as long as the call.
- A list pattern takes values out of an array: `let [a, b] = pair;`, `[first, rest @ ..]`. The others stay in it.
- A `match` by value takes only what gets a name. `Some((_, n))` took all of it, so that a value with a `drop` ended there and was gone afterwards.
- On macOS a program is started without a copy of the whole process first: in one that holds 800 MB it takes as long as in an empty one.
- `clack check` names a method that nothing has, with its place and the nearest name. Only `clack build` did.
- Two fields of a struct inside a struct can be borrowed at the same time.
- **`macro_rules!`,** with all fragment kinds but `lifetime`, repetitions, macros that call themselves, and macros that make items. A variable that a macro makes does not take the place of one of yours. A macro is known in the file that defines it, below its definition.
- **`#[cfg]`, `#[cfg_attr]` and `cfg!`** for the system, the processor, `test`, `debug_assertions` and features. `--features a,b` turns features on; `[features] default = [..]` in `clack.toml` names those that are on. What is left out must parse, and is then forgotten.
- **Macros:** `concat!`, `env!`, `option_env!`, `stringify!`, `line!`, `column!`, `file!`, `module_path!`, `include_bytes!`, `compile_error!`, `dbg!`, `format_args!`, `write!`, `writeln!`, `debug_assert_eq!` and `debug_assert_ne!`.
- **Text of bytes:** `b"..."`, `br"..."`, `c"..."`, and raw names such as `r#type`.
- `r#type` and other names that are words of the language.
- `#[ignore]`, `#[should_panic]` and `#[should_panic(expected = "..")]` in `clack test`; `#[path = ".."] mod`, and modules in `name/mod.rs`; `extern "C" fn` is read in types.
- `&0`, `&true` and `&CONST` can be returned and kept, and take the type that is wanted. `if c { &name } else { "none" }` is a `&str`.
- `let all = v.iter().map(..).collect();` finds its type in what is done with `all` later.
- `.and_then(Value::as_str)`, `.map(Into::into)`, `.map(i64::abs)` and `collect::<Result<Vec<_>, _>>()` find their types.
- `as_ref()`, `as_mut()` and `as_deref()` of an `Option` or a `Result`, and `for x in option`.
- References that `for x in v.iter_mut()` hands out can be kept in a list.
- An iterator of your own has the adapters `filter_map`, `flat_map`, `take_while`, `skip_while`, `map_while`, `step_by`, `inspect`, `peekable` and `by_ref`, and can be collected into a `Result`, an `Option`, a `String` or a `Map`.
- `<`, `<=`, `>` and `>=` on options, results, tuples and lists. `find`, `split`, `contains`, `starts_with` and `ends_with` take a list of characters.
- As in Rust, a block ends a `match` arm: `{ .. }` followed by `(a, b) =>` is no longer read as a call.
- A `match` that only copies, such as `Some(n)` of an `Option<i64>`, no longer uses up what it matches.
- `verify --strict` refuses a promise of a generic function that nothing uses, because it is proved for each type.
- `DefaultHasher` gives the numbers it gives in Rust, the same in every run. `impl Hash` and `impl Hasher` by hand work, also for the key of a map.
- `tokio::time::interval_at`, and `set_missed_tick_behavior`, `reset` and `period` of an interval.

### Async, tasks and threads
- **`async fn`, `async` blocks and `.await`,** as ordinary code that waits where it stands, and **`std::task`**: `spawn`, `spawn_blocking`, `timeout`, `join`, `abort`, `is_finished`, with `join!` and `select!`. A task that is aborted, or whose time is up, leaves at its next waiting point and releases what it holds. Waits on sockets, processes, channels, sleeps and HTTP requests are cut short. [What differs from tokio](docs/async.md). `?` and `return` in an `async` block go to its end. A panic in a task is an `Err` for who waits for it, and the program goes on. Closures and chains work in tasks, and tasks in closures; A `#[linear]` value is checked through all of them.
- **Channels of any type and semaphores for tasks**: `std::task::mpsc`, `oneshot`, `broadcast`, `watch` and `Semaphore`, with tokio's names. What a task still holds of them when it panics is released.
- **Generic code with tasks:** `async` functions, tasks, channels and handles of type parameters, and closures that are values in tasks and channels.
- **`std::thread::spawn(move || ..)`** with a `JoinHandle`: one kind of handle for threads and tasks. A closure that borrows something is refused there, and a panic is an `Err` for who joins it.
- **`std::thread::scope`** and `Builder::spawn_scoped`: threads that borrow what is around them. The borrow checker sees what each of them uses until all have ended. A `Cell` or `RefCell` that several threads could reach is refused, also in `thread::spawn`.
- `#[tokio::test]` marks a test.
- **Tasks and the standard library together:** `Arc<Mutex<..>>` in tasks, `std::task::Mutex` and `RwLock`, `Duration` in `timeout` and `sleep`, `Command` with a time limit and `kill_on_drop`. The names `tokio::..` and `tauri::async_runtime::..` lead there.

### Standard library, JSON and HTTP
- **Rust's standard library under its own names:** paths, files, `io`, `Command`, time, `HashMap` and the other collections, `Arc`, `Mutex`, `RefCell`, `mpsc`, atomics, sockets, `Cow`, and the methods of text, characters, lists, options, results and numbers. [The guide](docs/guide.md#rusts-standard-library) lists them, and what differs from Rust. A program that uses none of it is no larger.
- **Closures, generics and JSON work with that library:** iterator chains over every collection, `chars`, `lines`, `Path::components` and `read_dir`; `.map(String::from)`, `.and_then(Path::parent)`, `or_insert_with(|| ..)`; `Rc<dyn Trait>` and `Arc<dyn Fn(..)>`; and the collections, paths, times and shared values in typed JSON.
- **Typed JSON as in Rust:** `#[derive(Serialize, Deserialize)]` with the `#[serde(..)]` attributes, `serde_json::from_str`, `to_string`, `to_value` and the like, `serde_json::Value`, `Map` and `json!`. Output, error text, line and column are those of serde_json. Nothing has to be added to a project.
- `T: Serialize` and `T: DeserializeOwned` as bounds, `impl Serialize` and `impl Deserialize` of your own, and `serialize_with`, `deserialize_with` and `with`.
- `BinaryHeap`, `Command::envs`, the set operators `|`, `&`, `-` and `^`, and `&mut R` where a `Read` or `Write` is asked for.
- **`http::send`** with time limits, bearer and basic authorization, query and form fields, redirects, `https_only`, a size limit and downloads to a file. `HttpResponse` has a new field, `error_kind`, which tells time-outs, connection failures, TLS failures and error statuses apart.
- `?` makes a `Box<dyn Error>` of an error or a `&str`.
- `let it = v.iter();` refers to `v` and copies nothing; before, it could copy the whole list, and a list of values with a `drop` was refused.
- The elements of a list with a name for its iterator (`let it = v.iter(); for x in it { r = &x[0]; }`) and of the parts that `chunks` and `windows` give are where the list has them, and can be kept as long as it is there.
- `std::fs::write` takes whatever is given as `impl AsRef<[u8]>`. `Source::new(v.into_iter())` works where the `impl` asks for `I: Iterator`. A private function of a package can be given to `std::thread::spawn` in it.
- `&n` of a name that is a reference itself, kept where a `&&T` belongs (`list.push(&n)`, `Some(&n)`, a field, a tuple, a method that keeps it), is refused when `n` ends before it, as in Rust. It was accepted and read a variable that was gone.
- `(a..b).rev()` that is boxed (`Box<dyn Iterator>`) or given to a function that takes `impl Iterator` goes from the end; it went from the front. `for x in` a `Box<dyn Iterator>` and `list.extend(it)` of any iterator are taken.
- Numbers are Rust's to the last bit: `powi` multiplies instead of calling C's `pow`, and `tanh`, `atan`, `exp_m1` and the like of an `f32` are its own functions and no longer those of `f64`, rounded.
- A socket or a pipe that is set to nonblocking says `WouldBlock` in a thread, too; there it waited, for ever if nothing came.
- `i128` and `u128` in JSON are read and written whole; they were cut to 64 bits.
- `s.split(delims)` with a variable array or slice of characters returns views into `s`, fixing a use-after-free when collected into `Vec<&str>`.
- String methods with an empty pattern `""` (`split`, `rsplit`, `splitn`, `rsplitn`, `split_terminator`, `rsplit_terminator`, `split_inclusive`, `match_indices`, `matches`, `rmatch_indices`, `replace`, `replacen`) match Rust without hanging or cutting UTF-8 characters; `rsplit_terminator` scans from the end.
- `Vec::windows(0)`, `chunks(0)`, `chunks_exact(0)` and `rchunks(0)` panic instead of looping or returning empty slices.
- `str::parse` handles negative `i128` values and `i128`/`u128` numbers above `u64::MAX`.
- `SystemTime` stores seconds and nanoseconds like Rust, avoiding overflow on spans over 292 years and supporting far-past and far-future `checked_add`/`checked_sub`.
- `Iterator::zip` evaluates its second iterator lazily and accepts infinite second iterators such as `std::iter::repeat`.
- `&self` methods on unary-negated floats such as `(-f64::NAN).total_cmp(..)` materialize a temporary instead of taking the address of an rvalue.
- `Command` debug output formats deduplicated environment variables with `env -i` and `env -u` instead of stale or removed entries.
- `Path::with_extension` and `PathBuf::set_extension` panic when the extension contains `/`.
- `Duration::from_secs_f64` and `from_secs_f32` panic on non-finite and out-of-range values, and `Duration` debug formatting obeys width, alignment and fill specifiers.
- `str::to_lowercase` applies Unicode `Cased` and `Case_Ignorable` rules for Greek final sigma.
- `BTreeMap::range` and `BTreeSet::range` panic on inverted bounds even when no stored key lies between them, and accept `std::ops::Bound` tuples.
- `{:?}` and `escape_debug` escape Unicode combining marks as in Rust, leaving non-leading combining marks unescaped in `str::escape_debug`.
- `f32` display and debug print the shortest round-trip decimal for subnormals, `str::parse::<f32>()` parses directly without double rounding, and `{:.N}`/`{:e}` always use `.` regardless of `LC_NUMERIC`.
- `Vec::sort_by_cached_key` computes each key once, and `Vec::is_sorted_by_key` evaluates each element key once.
- Negative `isqrt()` and `from_str_radix` outside `[2, 36]` panic as in Rust.
- `HashMap::entry` and `BTreeMap::entry` return `Entry::Occupied`/`Entry::Vacant` enums, `Iterator::rfold` and `Peekable::next_if_eq` work, `Iterator::scan` infers `&mut` state without annotation, and `vec![..].chunk_by(..).collect()` works on temporary vectors.
- **`include!`**: the items, statements or expression of a file are read where it stands.
- A type of yours may have the name of one in a C header, such as `rlimit`.
- An `Rc<T>`, `Arc<T>` or `Weak<T>` that is there already becomes one of `dyn Trait`, with the same count.
- **`Arc`, `Rc`, `Weak` and `Box` are one pointer, as in Rust:** 8 bytes, where an `Arc` took 48 and a `Box` 32, and one block of memory with the counts in it. An `Arc<dyn Trait>` takes 16 bytes, and an `Option<String>` 24, where it took 32.
- `size_of::<T>()` of a type that nothing else in the program uses builds.
- `if H::is_free(a) { Some(&mut a.v[0]) }` builds where `a` holds references: what a function of a type was only asked no longer stays lent.
- A field that is said to hold only `&'static` references gets no other, also through `push`, a pattern, a lock or an `Arc`. Such programs were accepted, and a thread could read what was gone.
- `let mut r = &list[0];` that is given other references later is a reference. It was a copy, and a function that returned it returned the address of that copy.
- What an arm of `join!` or `select!` changes through a `&mut` from outside, no other arm can use. Two arms may still change two fields.
- What a closure is given ends when the closure returns, as in Rust. A lock guard given to one stayed until the end of the statement, and the next `lock()` in it waited for ever.
- `Option<&T>` is compared with `Option<T>`'s `as_ref()` in either order, also by `assert_eq!`; an iterator with a name can be reversed, cloned in a closure and stepped by a closure that is kept; `std::ptr::eq`.

### C and packages
- **`*const T` and `*mut T`** are addresses that only C follows. `ptr::null()`, `p.is_null()` and casts between them work. `v.as_mut_ptr()` and `&mut x as *mut T` can be written right in the argument of a C function; keeping such an address, or `*p`, is refused.
- `#[link_name("symbol")]` on a declaration in `extern "C"` gives it another name in C, so that one symbol can have several signatures, as `objc_msgSend` does. Such a function takes `&str` as a `const char *` (a NUL byte inside is refused), `&Vec<u8>` and other lists of numbers as a pointer to them, and `fn(..)` as a callback: the name of a function of the program that takes and returns those numbers.
- **A [libc](library/libc) package:** the calls, constants and structs of the C library that programs use, under the names of Rust's `libc` crate, for macOS and Linux on arm64 and x86_64. Every call needs `unsafe`. A test compares them with what the C compiler says.
- **New packages:** `codec` (URL-safe base64, UUIDs), `datetime`, `keychain` (macOS), `pty`, `sodium` (Ed25519, X25519, ChaCha20-Poly1305 from libsodium 1.0.23, ISC licence), `sqlite` (the system's SQLite), `syscrypto` (random bytes, SHA-256, HMAC, HKDF; macOS), `sysinfo` and `unixsocket`. Add one with `clack add NAME`.

### Fixed
- **A `#[linear]` value is checked where its type is only inferred** (soundness). `let t = mk()?;` and then nothing was accepted; so were values held in an `Option`, `Result`, list, tuple, enum or struct field, bound by a `match`, or handed out by a `for` loop. All of these are refused now, and so are copying such a value, writing over it, and leaving a loop over such values early. A struct that holds one is used up once each of them has been taken out. Reading a field of one is no longer reported as a second value that is never used. The rules hold through patterns, guards, labels, `break value`, `let`-`else`, `if let` chains and closures. Methods of the library that would lose or copy one, such as `unwrap_or`, are refused.
- What has a `drop`, and so also an `Rc`, an `Arc` and a struct with one in it, is moved out of a field where a method takes it by value (`self.engine.run()`), where it goes into a list or a tuple (`vec![w.e]`), and out of a `Box<dyn FnOnce()>`. It was copied with everything in it, and what was then written to the copy was lost, without a word. A loop over a list behind a guard (`for k in cell.borrow().iter()`) went through such a copy, too. To use a field after it was moved is refused (`CL4003`).
- A closure or a function that gave `v.iter()` of something behind a `&` could read memory that was no longer there.
- An `if` or `match` with a `&T` in one arm and a struct `T` in another could read memory that was no longer there. It is refused, as in Rust.
- A reference to a copy that ends before it is refused when the program is built (`CL6001`), with the name of the copy. Rust accepts some of these programs; writing `&` and the place, or `.clone()`, makes them work here.
- `s.find("x")?` went on with `-1` where there was nothing to find. It now returns `None`.
- `return Ok(true)` in a function that returns a `Result<i64, _>` is refused. It gave `Ok(1)`.
- `?` in a closure or an `async` block converts the error with `From` where only the end of the block says its type. It gave the unconverted error.
- `v.iter().take(2).chain(w)` left out all of `w`; so did `take_while`, `map_while`, `scan` and `zip` before a `chain`.
- A trait implemented for `&T`, `&mut T` or `Box<T>` as well as for `T`: a method call takes the one that Rust takes, also in generic functions and through `dyn`.
- A `&mut dyn Trait` can be returned, kept in a struct and given to a generic function.
- `let Pair { a, b } = p;` of a generic struct.
- `drop(x)` now builds, and releases what x holds at once; it passed the checks and then failed in the C backend.
- **A loop without `break` never ends,** so it fits any type: `fn f() -> Result<i64, String> { loop { return Ok(1); } }` no longer fails with `CL3003`. A `loop` left with `break value` has that value, and builds; the value was thrown away before.
- `?` on a `Result` with a linear value in it, inside a closure or an `async` block, was refused although the value was used.
- A guard that said no still used up the matched value.
- An arm after an arm that is a block can start with `(` or `[`.
- `&5` can be the value of an arm or of a function, and can be a `&u8` or a `&f32`. It was always a `&i64`.
- An arm of `join!` that reads a number which another arm changes is refused, as in Rust. It read the number as it had been before.
- An abort that came just before a `select!` began to wait was lost, and the task went on until one of its arms was over.
- A program started with `process::pipe_spawn` held the pipes of those started before it, so that they never saw the end of their input.
- A handle such as `sync::mutex_new()` can be used more than once in a task.
- `{:?}` could stop the build with `call to undeclared function 'cl_show_..'`.
- `include_str!` failed in a `--release` build started from another folder.
- A build was answered from the cache after a file read by `include_str!` had changed.
- Two functions with a `use std::{..}` each were refused when the two lists ended alike.
- `clack cache gc` during a build could take away the runtime that the build was about to link (`no such file or directory: ..libclack_rt.a`). It waits for the builds that use the cache now, and leaves the programs that `clack run` has started.
- Concurrent map hashing on program startup waits until the SipHash seed is ready, so threads never race on the seed or hash with different keys.
- Concurrent `process::pipe_spawn` calls no longer share a slot, and a stopped task waiting on a pipe child now reaps the child and releases its slot and buffer.
- `std::io::stdin().lock()` now synchronizes the shared stdin buffer across threads.
- Passing a trimmed or sliced `&str` to C, filesystem, environment, network or process calls now ends it with a NUL safely without reading past the slice; embedded NUL bytes are still refused.
- `process::pipe_read_line` with a very large timeout no longer overflows or times out immediately.
- `i64::MIN % -1` and `i128::MIN % -1` now panic on overflow, as in Rust.
- JSON Pointer lookup on empty segments (`"/"`, `"/a//b"`) no longer leaks memory.
- A failed `CommandExt::exec` now restores the process environment, closes temporary pipe descriptors and frees its allocations.
- `Duration` `{:?}` formatting rounds `Duration::new(u64::MAX, 999_999_999)` to `18446744073709551616s` instead of wrapping to `0s`, handles precisions beyond 20 digits, and avoids overflow on long precision specifiers.
- `fs::write_atomic` now flushes and syncs the temporary file before renaming it and opens it with `O_CLOEXEC`, and `fs::remove_dir_all` rewinds directories while unlinking.
- Inserting many keys into a sorted map (such as `serde_json::Map`) is now O(1) amortized instead of rebuilding the hash index on every insert.
- `datetime::parse` no longer panics when a non-ASCII month or weekday name splits a UTF-8 character; it returns `Err`.
- `datetime::from_unix_ms` no longer overflows on `i64::MIN`; `datetime::parse` supports `%R`, signed `%Y` years and records parsed time-component flags while rejecting `Z` for `%z`/`%:z`; `datetime` pads negative years to 4 digits and rounds sub-minute offsets to the nearest minute in RFC 3339 and `%z`/`%:z`.
- An `Arc` wrapping a channel end or a `Semaphore` no longer races across tasks or frees the end early when one task panics.
- Awaiting `tx.closed()` on a bounded `std::task::mpsc` channel no longer blocks `tx.send()` or steals wake-ups from waiting senders.
- A cancelled or timed-out `std::task::Mutex` or `RwLock` lock never hands out an unlocked guard; `blocking_lock` waits until it holds the lock.
- `std::sync::mpsc::Receiver::into_iter()` and `for x in rx` keep buffered messages while the iterator lives and close the channel when the iterator drops.
- A panic while initializing a `LazyLock` or lazy `static` now poisons it instead of hanging later threads forever; `OnceLock` retries after a panic, as in Rust.
- `Condvar::wait` and `wait_timeout` keep `Mutex` poisoning active if the thread panics after waking.
- `std::sync::mpsc::sync_channel(0)` now follows rendezvous rules: `try_send` returns `Full` with no waiting receiver, and `send` returns `Err` if the receiver drops.
- `RwLock::read()` and `std::task::RwLock::read()` return read-only guard types that refuse writes through them.
- `TcpStream` and `UnixStream` `set_read_timeout` and `set_write_timeout` reject `Some(Duration::ZERO)` with `InvalidInput` and saturate large durations, as in Rust.
- `std::thread::Builder::spawn` sets the thread name before returning, so `handle.thread().name()` sees it at once.
- `std::http`: `save_to` marks its temporary file `FD_CLOEXEC`, `query` inserts before `#fragment`, duplicate response headers are preserved, raw `POST` no longer injects `application/x-www-form-urlencoded`, empty `PUT` sends `Content-Length: 0`, and `303 See Other` rewrites `PUT`, `PATCH` and `DELETE` to `GET`.
- `broadcast::Receiver::recv` and `watch::Receiver::borrow` now call a user-defined `impl Clone`; low-level `sync::mutex_lock` stops the program for a mutex that was dropped or that this thread already holds, instead of returning unlocked. The number 0 still means no mutex.
- `tokio::time::Interval::tick()` no longer advances its schedule when cancelled in `timeout` or `select!`.
- `tokio::runtime::Runtime` tracks tasks spawned on it and cancels them on `drop`, `shutdown_background` and `shutdown_timeout`.
- `library/pty` can open a master/slave pair that keeps the slave descriptor open, passes custom `argv[0]`, preserves pixel dimensions and reports OS errno codes.
- `library/unixsocket` `connect` waits for `POLLOUT` and checks `SO_ERROR` on `EINPROGRESS` instead of closing and recreating the socket.
- `library/sysinfo` queries the per-process `KERN_PROCARGS2` buffer size on macOS instead of allocating `KERN_ARGMAX` (1 MiB) per call, and can read command line and environment together.

## v0.6.2 (2026-12-23)

- **Decimal numbers are rounded after each step, as in Rust.** `a * b + c` was one step with clang on arm64 and two with gcc, so `0.1 * 10.0 - 1.0` printed `5.551115123125783e-17` on a Mac since 0.6.0, and `0` in a Linux program made by gcc. It is `0` everywhere again. The one-step form is `a.mul_add(b, c)`, as in Rust. Loops with much of this arithmetic take longer than before: in our benchmarks the orbits of planets take about 50% longer and the Mandelbrot set about 20%. C is ahead of Clack in those two now, and [Clack is the fastest in 18 of 22](docs/guide.md#measured) instead of 19.
- **On Linux a one-line program builds from nothing in 10 ms,** against 16 ms in C with gcc, 27 ms with clang and 60 ms in Rust. It took 20 ms. If both are installed, gcc now makes the small programs without a loop, because it starts faster, and clang all others, because its loops are faster. With `CC` you still choose yourself.

## v0.6.1 (2026-12-23)

- **Clack 0.6.0 did not build on Linux without the libcurl development package.** Only programs that use `std::http` need it, as before. On Linux without it, `make install` stopped with `curl/curl.h: No such file or directory`.

## v0.6.0 (2026-12-23)

### Added
- **A package manager** ([docs/packages.md](docs/packages.md)). `clack add args` writes one line into `clack.toml` and the exact version into `clack.lock`. Also `remove`, `update`, `install`, `outdated`, `tree`, `search`, `vendor` and `publish`. A package comes from a registry, a folder or a Git repository.
  - Nothing in a package runs when you add or build it. The lock holds the SHA-256 of each package, and altered content is refused.
  - There is always an answer: each package is there once per major version, and two major versions live side by side.
  - A registry is a folder of plain files on any web server. `clack publish` first builds a small project that uses the finished package, and refuses files that look like keys or passwords.
- **Six packages to start with** ([packages](packages)): args, color, csv, glob, semver and toml.
- **More of the language:** `if let`, `while let` and `let .. else`; `for (i, x) in v.iter().enumerate()`; `for (k, v) in &map`; slices of text and lists (`&s[1..]`, `v[..3]`); `for c in s.chars()`; byte literals (`b'a'`); `text + &more`; `struct P(i64, i64)`; `P { x: 1, ..other }`; functions, structs and constants inside a function. A number without a type takes the type it is used with.
- **Text formats as in Rust:** `{:>8}`, `{:*^20}`, `{:+}`, `{:#x}`, `{:08b}`, `{:>width$}`, `{:.2}` and `{name}` also for constants. `{:?}` shows what is in a struct, an enum, a tuple, a map, a list or an option.

### Faster
- **A one-line program builds from nothing in 21 ms,** against 40 ms in C and 70 ms in Rust. It took 563 ms. The runtime is ready inside the compiler, the generated C no longer reads the system's headers, and Clack links ordinary programs itself on macOS and Linux. What it does not know goes to the system's linker, and `CLACK_LINKER=system` always uses that.
- **Large programs** are compiled in several parts at once, and a build where nothing changed is answered without reading the program again.
- **Programs run faster:** no copies for arguments that are only read, small functions go into their callers, `push` without a call, SHA-256 in hardware on Linux too, and JSON objects with many keys have an index. In [22 programs](docs/guide.md#measured) written the same way in Clack, C, Rust, Go and Swift, Clack is now the fastest in 19 and within 3% of C in the other three.
- A one-line program is 3.7 KB on Linux; it was 71 KB.

### Changed
- **`v.insert(i, x)` on a list inserts.** It replaced the element at `i`, without a word. **If your code relied on that, write `v[i] = x`.**
- **A struct needs all of its fields** (`CL3007`), or `..other` for the rest. One that was left out was empty or zero, without a word, and `..other` was not looked at.
- **A text format that Clack does not know is refused.** It was ignored: `{:>8}` printed a number as if `{}` stood there.
- `list[i].change(..)` is refused if what stands in the parentheses changes the list itself (`CL4004`), as in Rust. It could write to memory that was already free.
- `break` and `continue` outside a loop are refused (`CL3013`). The C compiler refused them before.
- A value that is no `Json`, put into one with `set` or `push`, is refused by Clack, with the function that makes one. The C compiler refused it before.
- Debugging information no longer names the temporary folder of the build, and two builds of the same source on Linux are the same byte for byte.

### Fixed
- A function or constant inside a function was not found, or was taken for one of the same name outside it.
- `value.unwrap_or(..)`, `text.replace(..)` and the like could read memory that was already free, if working out the argument changed where the value came from.
- The largest numbers of `u64` and the smallest of `i64` can be written out.
- `todo!`, `unimplemented!` and `unreachable!` work.
- The download for macOS starts on macOS 14 and newer, and is signed. The one of 0.5.3 needed macOS 27.
- `clack cache gc` also removes what builds that were killed left behind, and the next build in a folder does so too.

## v0.5.3 (2026-12-22)

### Fixed
- An enum variant called `old` can hold two or more values: `E::old(3, 4)`. It was refused (`CL3006`).

## v0.5.2 (2026-12-22)

### Soundness
- A `&mut` reference can no longer be lent twice at once, and what it came from can no longer be moved or changed while it is lent. This now also covers `&mut *x`, `(*x).push(..)` and `*x = ..`, a field or element behind a reference, a reference kept in a struct, array, `Vec` or `Option`, a `match` binding and a `for` variable (`CL4004`, `CL4003`).
- A reference to a local can no longer outlive it by being returned in a wrapper, or by being stored in something the caller holds, directly, through another function, or through a `&mut` that is itself inside an `Option`, `Vec`, tuple, struct or enum, also when one argument holds both the place and the reference (`store((dst, &b))`) (`CL4005`). 0.5.1 compiled such programs, and they read freed memory.
- Nothing is changed through a shared reference: `v.push(1)` on a `v: &Vec<i64>`, a `&mut self` method on a `&T`, `r.iter_mut()` and `match &mut r` on an `r` that is a `&T` are refused (`CL3008`, `CL4004`). 0.5.1 compiled the first two and changed the caller's value, and with a second reference in use such a program could read freed memory. The same holds where the type is not written: a `&T` out of an `Option`, `Vec`, `Map`, tuple, `match` or `if` cannot be used as a `&mut T`, and neither can a `&mut` seen through a `&`. Where Clack cannot tell whether a value is a `&` or a `&mut`, it refuses to change it or to loop over it and asks for the type (`CL3003`). **Code that relied on it needs `&mut`.** A `Json` is a handle and can still be changed through `&Json`.
- What a match or a loop over a shared reference binds (`match &o { Some(x) => .. }`, `for x in &v`) is a copy in Clack, so a reference to `x`, or to a part of it, cannot be kept after the arm or the loop body (`CL4005` or `CL4004`), also with `let it = v.iter(); for x in it`. Rust allows that; in Clack, index the original instead (`&v[i]`). A change to `x` itself only changes the copy; `x.iter_mut()` is refused (`CL3008`).
- There is only one of each `&mut`, and so of every value that holds one. Reading such a value takes it out of its place, whatever is around it: `{ t.0 }`, `if c { t.0 } else { .. }`, a `match` arm, `o?`, `o.unwrap()`, `for x in list` and `list.into_iter()`. The place is empty afterwards (`CL4003`). Nothing is taken out from behind a reference or out of an element (`CL3008`, `CL4004`); match on it, or lend it with `&mut *x`. `get`, `first` and `last` lend a `&`. `clone()` is refused (`CL3008`). `[r; n]` and `vec![r; n]` cannot repeat a `&mut` (`CL4004`). 0.5.1 compiled such programs, and two names could then change one thing or read freed memory. Two valid programs that 0.5.1 compiled are refused as well. `q.clone()` on a `&` to such a value only copies the `&` in Rust; write `let r = q;`. And what a function returns out of a `&mut` parameter counts as lent from it, so `take(&mut list)` cannot be called twice while the first result, itself holding a `&mut`, is in use.
- A reference to a value without a name ends with the block that value is made in (`CL4005`): `r = &vec![1];`, `r = &f().list;`, `r = f().method();`. The same holds where a value is given and a `&` is expected, as in `l.push(o.unwrap())` for a list of `&`. 0.5.1 compiled such programs, and they read freed memory. It also holds for the receiver of a method: `make().store(&mut list)`, where `store` puts a `&self.x` into the list, and `list.push(make().iter())`. Rust keeps a few of these longer, for example `if c { &vec![1] } else { &a }` or `r = &3;`; in Clack, give the value a name first.
- A change made through a `&mut` always reaches the thing itself. In these cases the program changed a copy instead, without a word: `for x in &mut v` and `v.iter_mut()` (also `let it = v.iter_mut()`), `match &mut o { Some(x) => .. }` and a match on `&mut` of any other type, a `&mut` in a `vec![..]`, array or tuple whose type is not written, `let r = &mut s` for a `String`, and a method called on what another method returned (`b.add(1).add(2)`, where the second `add` was lost). **If your code worked around this (by writing the changed value back, say), it now takes effect twice.**
- A value taken out of an `Option`, `Vec`, tuple or `match` without its type written is moved like any other, so it cannot be used a second time (`CL4003`). Before, two names could hold one `&mut`. What was bound through a shared reference can be used again.
- Whether a method consumes, borrows or changes its receiver is decided by the receiver's own type. Two types with a method of the same name could be confused before.
- What a list, a map, an option, a tuple or an array holds is part of its type wherever a value goes: a variable, an assignment, an argument, a field, a result. `let v: Vec<i64> = bytes;` with a `Vec<u8>` is refused when the program is built (`CL6001`, or already by `clack check`, `CL3003`). 0.5.1 compiled it, and after `v = bytes;` the program read past the end of the list. **To convert, copy the elements into a new list.**
- A type that is not written is found out from how the value is used, and there is only one: `Vec::new()`, `vec![]`, `Map::new()`, `None`, the error type of `Ok(..)`, and each `_` of `Vec<Vec<_>>`. Before, an empty list was a list of `i64` unless a `push` in the same block said otherwise, and a `_` or a bare `Vec` let every type in, so `let mut a: Vec<Vec<_>>; a = bytes; let b: Vec<Vec<i64>> = a;` read past the end of the list (`CL6001`). The same holds for a reference: `let mut a: &_;`, `Option<&_>`. A reference is no longer taken for a reference to a reference (`CL6001`). Clack holds a `&String` in a variable as the string itself, so a `&&String` cannot be made from it. (An `Option<&mut _>` is refused in a `match`, `CL3003`: write the type out.) Empty lists, maps and `None` that get their type from an argument, a result, a field or an assignment compile now; 0.5.1 refused some and gave others the wrong size. The type of a field, like that of a parameter, has to be written in full (`CL3003`).
- `?` hands on an error only as the type it has: a `Result<_, Vec<u8>>` in a function that returns a `Result<_, Vec<i64>>` is refused, and so is an `i64` error where a `u8` is returned (`CL6001`). 0.5.1 read past the end of the list, or cut the number off.
- An `Option` or `Result` of your own is never taken for the plain value inside it, whether it is a variable, an element, a field, a method's result or the error that `?` hands on: `v.push(o)` with an `Option<u8>` on a `Vec<u8>` is refused (`CL6001`), and so are `o[0]`, `o.len()` and `for x in o` on an option of a list. **Take the value out first**, with `match`, `?` or `o.unwrap()`. 0.5.1 took it out without a word and stopped the program where there was none. The same goes for what `Map::get`, `Vec::get`, `pop`, `first` and `last` give: `m.get("a").unwrap().len()`. What the library gives as the plain value, such as `std::env::var(..)`, `std::fs::read_to_string(..)` and `parse_i64()`, still is that, also after `let`. To lend such a variable with `&mut`, take the value out first, or write what it is: `let mut s: Option<String> = std::env::var("X");`. Given without a `&` where a `&mut` is expected, it is refused too; 0.5.1 lent it unseen, so one value could be given for two `&mut` and freed memory be read. Who only looks at it takes it with or without the `&` (`fn f(p: &String)`, `f(s)`, `f(&s)`) and borrows it like any other value; 0.5.1 refused `f(&s)`, and `f(s)` could print something else. In a list, a tuple or an option write the `&`.
- A number keeps its value when it goes into a list, a map, an option or a variant, or the program is refused (`CL3003`): `let v: Vec<u8> = vec![300];`, `v.push(big)` with an `i64`, `v.push(2.5)` on a `Vec<i64>`. 0.5.1 stored 44, the lowest byte and 2, without a word. **Write the cast (`big as u8`) where cutting off is meant.** The type may also come from the first element (`vec![1u8, 300]`) or from what a method returns (`o.unwrap().push(300)`). An `i8` in a `Vec<u8>` or `Vec<u16>`, a `u8` in a `Vec<i8>`, and an `i64` in a `Vec<f32>` or `Vec<f64>` need the cast too. Not checked: an `i64` that goes into a `Vec<u64>`, or the other way round, keeps its bits.
- `std::` paths always name the standard library. A user function with the same last name (`parse`, `run`, ...) was picked instead by the type checker and by contract checking.
- `#[requires(..)]` and `#[ensures(..)]` on a function are contracts, like `requires { .. }` and `ensures { .. }`, also in the Rust dialect. 0.5.1 read them and checked nothing, without a word. **Such a contract now stops the program when it does not hold.** Two kinds of functions have no body to check it in, with either form: on an `extern` function only `clack verify` looks at `requires`, and on a function that a trait only declares nothing does. On anything else than a function the attributes are refused, and so is `#[invariant(..)]` (`CL2001`).
- A function of yours called `new` or `old` is called. In 0.5.1, `new(1)` and `old(1)` gave back the 1. Inside a contract `old(x)` keeps its own meaning. `old` with two or more values and no such function of yours is refused there and elsewhere (`CL3006`); the others were ignored before.
- `crate::`, `super::` and `self::` paths, nested modules and `use` name exactly one item, and never a local variable that has the item's name. Before, only the last part of a path was looked at, so a call, and the contract checked for it, could belong to another module's function.
- The borrow rules were compared with `rustc` on 13,000 generated programs. Of the 5,825 valid ones, 5,626 compile and 199 are refused with an error (`CL4004`), nearly all because they use two parts of one thing at the same time, for example two fields of a struct inside another struct (`p.a.x` and `p.a.y`). Of the 7,175 that `rustc` refuses, 44 are accepted: 31 store one parameter in another, which Clack checks where the function is called; the other 13 were read one by one and are safe (they only read, use two different fields, or change something no reference is used for again). No valid program that 0.5.1 accepted was refused.
- Another 21,229 programs read a value that is or holds a `&mut` out of every kind of place, in every way there is, and pass it on (`tests/trust/gen_only_one.py --more 4`; the test suite runs a quarter of them). `rustc` refuses 13,350 of them for ownership, and Clack refuses every one. The 5,839 that Clack accepts ran under AddressSanitizer without an error, and each valid one printed what `rustc`'s program prints. Of the 5,976 valid ones, 175 are refused: 120 because the type of a fixed-size array or of a reference has to be written, 54 because they clone a `&` to such a value, and one because of what a function returns, as described above.

### Language
- Two different fields of one struct or tuple can be lent at the same time, also when one of them is `&mut`: `two(&mut p.x, &mut p.y)`, `let a = &mut p.x; let b = &mut p.y;`, and the same behind a reference. They were refused (`CL4004`). Clack goes by the first field on the way, so `p.a.x` and `p.a.y` still count as one.
- `*x = ..`, `*x += ..`, `x.field = ..` and `x[i] = ..` work for the `x` of `for x in &mut v`, of `v.iter_mut()` and of `match &mut o`, also in a loop inside a loop, and for every other `&mut` whose type is not written (`let x = o.unwrap(); *x = 2;`). They were refused as "assignment to an immutable place". What is assigned that way must be of the right type (`CL3003`), and the field must exist (`CL3007`).
- `if` and `match` arms, a minus sign and sums of literals work for `f32` as for whole numbers: `let x: f32 = if c { 1.0 } else { -2.0 };`. They were refused as `f64`.
- `r.into_iter()` of a reference `r` goes over what it refers to and leaves `r` usable, as `&*r` and `&mut *r` do.
- `let b: &mut T = a` lends `a`, as in Rust, instead of giving it away.
- Modules may reuse a function or constant name; `alpha::who()` and `beta::who()` are now distinct, including as `std::thread::spawn` entry points. An unqualified name that fits several modules, or that two `use` lines bring in, is refused as ambiguous (`CL3002`), and so are two types with one name. Before, such programs failed in the C compiler or used the first constant found.
- `Vec::new()`, `Map::new()`, `String::from(..)` and the like always are the library's. A type of your own with a `new(n)` or `from(n)` made every one of them in the program fail with "wrong number of arguments", and two types could not both have a `new`.
- A type means the same by a path (`a::S`, `crate::a::S`) and by an alias (`type Id = i64;`) as by its own name. Aliases of numbers, strings and vectors were refused as "expected Id, found i64". `Alias::new(..)` and `Alias::Variant` work for your own types; not for library types yet (`Name::from(..)` of a `type Name = String;`). Two modules cannot each have an alias of the same name yet.
- `use a::{b, c as d, e::{self, f}};` works for functions, constants and modules: groups and aliases were parsed but had no effect. A type cannot be renamed by `use` yet.
- A function or type with type parameters of its own (`fn id<T>`) is refused with a Clack error (`CL3003`) instead of one from the C compiler. They have never worked.
- A name inside a constant's initializer always means what it means where the constant is written, never a local variable where it is used.
- `let r: &i64 = &v[0]` and `f(&v[0])` work. References to elements were refused as "found &_"; now they are checked against the element's real type.
- Passing a `&mut T` variable lends it instead of consuming it when the function or method only uses it (no reference in its result or behind its other parameters). Elsewhere it is still given away; write `&mut *x` to keep it.
- `std::regex` supports `{n}`, `{n,}` and `{n,m}`. These patterns used to match nothing, silently. Patterns that would expand past a fixed size are refused, so they cannot exhaust memory.
- `String` has `rfind`, which returns what `find` does, from the end. A method that `String` does not have, or any method called with the wrong number of arguments, is a Clack error (`CL3009`, `CL3006`) that `clack check` reports too. Before, it passed the check and then failed in the C compiler, or the extra argument was ignored (`s.len(1)`).

### Standard library
- Commands started with `std::process` get the normal `SIGPIPE` back. When the Clack program itself had been started with that signal ignored (Python and many daemons do so), a command such as `yes | head -1` ended with "Broken pipe".

### Build
- `--release` binaries no longer contain paths of the machine they were built on. The runtime's messages named the build cache, usually below the user's home folder, and a program built by its absolute path named that. Files are now named from the project on, also by `__FILE__` in a project's C sources. This is not done for the MSVC compiler yet.
- Editing a header that a project's C source includes, or a library it links, now rebuilds the program. Only the C sources themselves were in the cache key, so the old program was returned. Headers and libraries are found the way the compiler finds them: next to the source, through the project's `-I`, `-L`, `-l`, `-include` and `-F` options, and through `CPATH`, `C_INCLUDE_PATH` and `LIBRARY_PATH`. Where only the C compiler can tell which file is meant (`#include MACRO`, `@file`), the result is not cached.
- The cache key includes the C toolchain's environment (`MACOSX_DEPLOYMENT_TARGET`, `SDKROOT`, `CPATH`, `AR` and the like) and the versions of `pkg-config` packages, so a binary built for one macOS version is never answered with one cached for another.

### Speed
- `clack check` takes longer, because it checks more: about 155 ms instead of 125 ms for a program of 1,900 lines. Builds, builds with nothing changed and the programs themselves take as long as with 0.5.1.
- The comparison with other languages is no longer in the README until it has been measured again with this version. `make bench` runs it.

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
