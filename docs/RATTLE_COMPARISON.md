# Clack and Rattle

## What Rattle proves

Rattle can carry proofs down to the [bytes of an executable]. Clack 0.6.0 <!-- audit: older Clack -->
cannot. It checks contracts with its own prover for ranges and linear
arithmetic, then emits C and trusts the C compiler and the linker.

- Rattle has dependent types. You write its contracts and proofs in [AnTT],
  a language and proof assistant. It can prove that a program does what its
  specification says, not just that it uses memory safely. In its
  [compiler example], the generated program provably prints what an
  interpreter returns. Clack has no dependent types and no proof language.
- Rattle's [verified backends] carry proofs from the compiler's intermediate
  code to the executable's bytes, for programs without foreign code. The
  proofs hold against a model of x86-64 and Linux, not the real hardware and
  operating system. The translation from source to intermediate code is
  trusted.
- Rattle verifies `unsafe` blocks too. A verified program without foreign code
  has no undefined behavior, assuming Rattle's trusted parts are correct.
  Clack trusts `unsafe` code.

Rattle's [threat model] lists what it trusts, including [foreign code]. Rattle
calls itself a [research preview] and lists [known holes].

## Why use Clack

- Clack is tested on macOS and Linux on arm64. It has a
  [Windows build script], but Windows is not tested. Rattle
  [supports x86-64 Linux only][Rattle build].
- On macOS and Linux, [building the compiler][Clack build] takes a C compiler
  and the usual shell tools. Ordinary Clack programs need a C toolchain, not
  Rust, Bazel or AnTT. Building Rattle's compiler from source
  [takes four to six hours][Rattle build] on 12 cores with 32 GiB of memory.
  That is the compiler, not your programs: for those, Rattle
  [aims for under 100 ms][Rattle goals] from an edit to a binary.
- You write `requires` and `ensures`, and Clack's prover tries to prove them.
  It needs no AI model or proof assistant. When it fails, you cannot supply a
  proof of your own. Rattle also [discharges routine proofs itself][Rattle proofs]
  and lets you prove the rest with a tactic or by hand.
- In one [benchmark][Clack benchmark] on an Apple silicon Mac, Clack 0.6.0 built <!-- audit: older Clack -->
  a small JSON program in 25 ms, both from scratch and after an edit (medians,
  release builds). A one-line program took 21 ms from scratch, against 40 ms in C
  and 70 ms in Rust. The benchmark did not measure Rattle.

## What a Clack build tells you

- The compiler checks how values are moved and borrowed. Checks it cannot
  prove, such as integer overflow or an index out of bounds, run when the
  program runs, even in release builds. Rattle's guarantees need a proved
  build; its [`--unproved` build][Rattle unproved] skips proofs and makes none.
- `clack verify` reports `contract-verified` only when it proves at least one
  contract obligation and leaves nothing unproved or to run time. Otherwise it
  reports `checked`. `--strict` rejects unproved contracts but still allows
  run-time safety checks.
- Clack can build a shared library that C or Python can load. `clack verify`
  cannot see those callers. The library checks `requires` at run time, so a bad
  argument stops the process. The [architecture notes] explain what Clack
  trusts.

Clack is derived from and inspired by Anthropic's Rattle and AnTT. See Clack's
[NOTICE] and the [Rattle license] for attribution.

[bytes of an executable]: https://github.com/anthropics/rattle/blob/main/rattle/compiler/backend/refinement/README.md#the-theorem
[AnTT]: https://github.com/anthropics/rattle/blob/main/antt/README.md
[compiler example]: https://github.com/anthropics/rattle/blob/main/rattle/examples/exprc/README.md#the-top-level-theorem
[verified backends]: https://github.com/anthropics/rattle/blob/main/rattle/README.md#how-it-works
[threat model]: https://github.com/anthropics/rattle/blob/main/rattle/docs/THREAT_MODEL.md#what-is-trusted
[foreign code]: https://github.com/anthropics/rattle/blob/main/rattle/docs/THREAT_MODEL.md#with-foreign-code
[Rattle build]: https://github.com/anthropics/rattle/blob/main/rattle/README.md?plain=1#L23-L62
[Rattle proofs]: https://github.com/anthropics/rattle/blob/main/rattle/README.md?plain=1#L5-L11
[Rattle unproved]: https://github.com/anthropics/rattle/blob/main/rattle/README.md#building-without-proofs
[research preview]: https://github.com/anthropics/rattle/blob/main/README.md?plain=1#L3
[known holes]: https://github.com/anthropics/rattle/blob/main/README.md#security-considerations
[Rattle goals]: https://github.com/anthropics/rattle/blob/main/README.md?plain=1#L11
[Rattle license]: https://github.com/anthropics/rattle/blob/main/README.md#license
[Clack build]: ../build.sh
[Windows build script]: ../build.ps1
[Clack benchmark]: ../bench/results/apple-silicon-arm64.json
[architecture notes]: ARCHITECTURE.md
[NOTICE]: ../NOTICE
