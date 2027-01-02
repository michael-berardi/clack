# Clack

Native speed, memory safety, and compile-time contract proofs — with no garbage collector and no lifetime annotations.

**#1 in 23 of 23 benchmarks** against C, Rust, Go, Swift, and Blood. **64× faster release rebuilds** than Rust LTO. **68 KiB** stripped JSON binaries.

[Website](https://paretocybernetics.com/projects/clack/) · [Benchmarks](docs/guide.md#measured) · [Guide](docs/guide.md) · [Examples](examples) · [Releases](https://github.com/michael-berardi/clack/releases) · [Changelog](CHANGELOG.md)

```rust
fn take(stock: i64, n: i64) -> i64
    requires { n >= 0 && n <= stock }
    ensures { result >= 0 }
{
    stock - n
}

fn main() {
    println!("{} left", take(10, 3));
}
```

Tests only check the inputs you remembered to write. Clack proves your function contracts across every valid input before the program runs — and rejects `take(10, 30)` at compile time with the exact failing line.

## Benchmarks

50,000 iterations of JSON parsing, canonical serialization, and SHA-256 hashing (`json_sha256_cli`), measured stock on Apple silicon (Clack 0.10.0, December 2026): <!-- audit: older clack -->

| Language | Runtime | Peak RSS | Release rebuild | Stripped binary |
|---|---:|---:|---:|---:|
| **Clack 0.10.0** <!-- audit: older clack --> | **10.9 ms** | **2.0 MiB** | **28.4 ms** | **68.1 KiB** |
| Rust LTO | 28.6 ms (2.6× slower) | 2.1 MiB | 1,826 ms (64× slower) | 344 KiB (5× larger) |
| Go | 110 ms (10× slower) | 12.6 MiB | 144 ms (5× slower) | 2.5 MiB (38× larger) |
| Node.js | 129 ms (12× slower) | 47.4 MiB | — | — |
| Python | 132 ms (12× slower) | 17.2 MiB | — | — |

- **23 of 23 wins:** #1 across all 23 programs against C, Rust, Go, Swift, and Blood on both CPU time and hardware cycles, with 35 KB release binaries on Apple silicon.
- **Instant compiles:** A cold compile finishes in **21 ms** (vs. 41 ms in C and 69 ms in Rust).
- **4× faster package installs than Bun:** Installing 200 packages from a local registry takes **52 ms** (vs. 211 ms for Bun), with zero install scripts executed and tampered hashes rejected.

[Full methodology, hardware specs, and raw results](docs/guide.md#measured) · [Package manager benchmarks](docs/packages.md)

## Why Clack

- **Rust-familiar syntax without lifetime fights:** Ownership and memory safety are enforced at compile time with no garbage collector and no lifetime annotations.
- **Compile-time contract proofs:** Declare `requires` and `ensures` right on functions. Clack proves invariants statically and eliminates redundant runtime bounds and overflow checks once proved.
- **Checked by default at runtime too:** Arithmetic overflow, out-of-bounds indexing, divide-by-zero, and unproved contracts stay checked in release builds unless statically eliminated.
- **Built-in property testing and concurrency exploration:** Parameterized tests generate inputs automatically and shrink failures to the minimal counterexample; thread tests explore hundreds of interleavings and replay the failing schedule deterministically. [Testing guide](docs/testing.md)
- **Metal GPU acceleration with clean CPU fallback:** Use `std::gpu` (or pass `--gpu` / `[build] gpu = true`) for demand-linked Apple Metal / MPS matrix compute, unified-memory buffers, and custom MSL kernels with zero extra link dependencies and automatic CPU fallback.
- **IDE support and WebAssembly out of the box:** Run `clack lsp` for live types and proof status in [your editor](editors/README.md), or compile the same code to [WebAssembly](docs/wasm.md).
- **Zero-script package manager:** `clack add args` installs content-addressed packages from [17 official libraries](docs/packages.md#whats-there) without running arbitrary code.

## Install

Requires a C compiler, `make`, and Git (included in Apple's Command Line Tools on macOS). Tested on macOS Apple silicon, Linux arm64/x86-64, and cross-compiled Windows 11 targets.

```sh
git clone https://github.com/michael-berardi/clack.git
cd clack
make install PREFIX="$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
clack doctor
```

[More install options](docs/guide.md#install)

## Your first program

```sh
clack new shop
cd shop
clack run
```

Replace `src/main.clack` with the `take` example above, then run and verify its contract proof:

```sh
clack run
clack verify --strict
```

Continue in the [language guide](docs/guide.md#your-first-program) or [agent language summary](skills/clack/SKILL.md).

## Compatibility and limitations

- Clack is pre-1.0, so syntax and standard-library APIs can change between releases.
- Proofs verify the contracts you declare, not unstated intent. See [What "verified" means](docs/guide.md#what-verified-means) and [Scope and limits compared with Rust](docs/guide.md#scope-and-limits).
- Architecture and lineage: [Compiler architecture](docs/ARCHITECTURE.md) · [Clack and Rattle](docs/RATTLE_COMPARISON.md) · [Contributing](CONTRIBUTING.md) · [Security](SECURITY.md).

## Privacy

- Clack collects zero telemetry, and your source code never leaves your machine.
- Network access happens only when fetching packages declared by your project.
- Build artifacts and packages live in a single local cache directory you can clear at any time.
- Full details are in [PRIVACY.md](PRIVACY.md).

## License

[Apache 2.0](LICENSE). Derived from Anthropic's [Rattle](https://github.com/anthropics/rattle) and AnTT; see [NOTICE](NOTICE). Built at [Pareto Cybernetics](https://paretocybernetics.com/projects/clack/).
