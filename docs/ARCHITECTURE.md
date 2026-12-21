# Clack Compiler Architecture & Assurance Model

Clack is designed around typed MIR analysis, explicit and truthful assurance
levels, zero per-repository build bloat, demand-linked runtime modules, and
portable native compilation across macOS (ARM64/x86_64), Linux (x86_64/ARM64),
and Windows (x86_64/ARM64).

## Compilation Pipeline

```text
Source Files (.clack / .cl / .rt / .rs)
  │  1. Atomic in-memory snapshot + SHA-256 (eliminates edit-during-build races)
  │     Trojan Source bidi/invisible Unicode guard (CL1002)
  ▼
Lexer & Parser (compiler/lexer.c, compiler/parser.c)
  │  2. AST + inline contracts + attributes (#![forbid(unsafe_code)], #![dialect(Rust)])
  │     Exact f32/f64 & subnormal literal preservation
  ▼
Semantic Analysis & Trust Linter (compiler/sema.c)
  │  3. Multi-file module graph, strict array/slice/sign/ordering type checking,
  │     effect checking (#[total], #[never_panics], #[pure], #[forbid(unsafe_code)]),
  │     Rattle-hole contract lints (CL5001–CL5004)
  ▼
Typed MIR + Path-Sensitive Borrow & Linearity Checker (compiler/mir.c)
  │  4. Three-address CFG, Polonius-style per-path borrow & method-loan tracking,
  │     sound #[linear] MIXED join enforcement, RAII drop insertion,
  │     for-range loop lowering, deterministic mir_sha256
  ▼
MIR Static Contract Prover & Evidence Ledger (compiler/verify.c)
  │  5. Local, deterministic, zero-AI-gate path-sensitive interval + affine prover;
  │     discharges requires/ensures/prove!/overflow/bounds;
  │     NEVER marks unknown as proved; emits .clack-evidence.json & .antt skeletons
  ▼
Verified-Semantics Portable C11 Backend (compiler/codegen_c.c)
  │  6. O(1) indexed proof lookup; zero-UB C11 lowering aligned with MIR evaluation
  │     order (checked two's-complement arithmetic, bounds checks unless proved_safe,
  │     #line DWARF debug info, CLACK_EXPORT cdylib visibility, optional C .h)
  ▼
Global Content-Addressed Build Cache & Native Linker (compiler/cas.c, driver.c)
  │  7. Pre-compiled cached libclack_rt.a + demand-linked optional modules
  │     (http, net, thread, ml) in ~/.cache/clack/cas/; Full RELRO on Linux ELF;
  │     optional --strip; atomic native binary publication; zero target/ bloat
  ▼
Native Binary / Staticlib / Verified cdylib (.dylib/.so/.dll) + .clack-evidence.json
```

## Explicit Assurance Levels

Clack never conflates language-level checks or runtime guards with full static
discharge or machine-code proofs. Every verification run reports its exact
assurance level and trust boundary:

| Level | Meaning | Trust Boundary |
|---|---|---|
| `checked` | Type-checked, path-sensitive borrow/linearity-checked, effect-checked, zero-UB runtime guards active on any unproved or runtime-checked operation (including when `runtime_checked > 0` or `unproved > 0`) | Clack front-end, MIR, C11 backend, host C compiler, libc/OS |
| `contract-verified` | All `checked` guarantees PLUS at least one contract proved, **zero** `unproved` obligations, **zero** remaining `runtime_checked` obligations, complete analysis (`!analysis_incomplete`), and every `extern "C"` explicitly marked `#[axiom]` | Clack front-end, MIR, MIR prover, C11 backend, host C compiler, libc/OS, declared `#[axiom]` FFI |
| `antt-skeleton-exported` | Optional `--emit-antt` exports MIR obligations as `.antt` proof skeletons for external checking with an independent AnTT installation (skeletons contain proof holes until checked externally) | External AnTT proof checker + target machine model |

## Trust Boundaries & Evidence Bundles

Running `clack verify --emit-evidence out.clack-evidence.json` or
`clack build --strict --emit-evidence out.clack-evidence.json` emits a
machine-checkable JSON ledger binding:

- `schema_version` and `assurance_level`
- `compiler_version` and `compiler_sha256` (hash of the `clack` binary itself)
- `target` triple and `backend_cc` version string
- Every input source file's exact `path`, byte `size`, and `sha256` from the atomic snapshot
- `mir_sha256` (canonical digest of the typed MIR)
- `binary_sha256` (digest of the emitted native executable or `cdylib`, when built)
- Complete `obligations` breakdown (`proved`, `runtime_checked`, `unproved`)
- Complete list of declared `#[axiom]` FFI functions and `unsafe_block_count`
- Explicit `trust_boundaries` array

Any modification to source, compiler, target, flags, or linked runtime invalidates
the content-addressed cache key and evidence digest.
