# Clack

Native speed, memory safety, and compile-time contract proofs — with no garbage collector and no lifetime annotations.

**Fastest in 22 of 23 benchmarks** (tied with C in 1, behind in 0) against C, Rust, Go, and Swift. **59× faster release rebuilds** than Rust LTO. **68 KiB** stripped JSON binaries.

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

50,000 iterations of JSON parsing, canonical serialization, and SHA-256 hashing (`json_sha256_cli`), measured stock on Apple silicon (Clack 0.12.1, January 2027):

| Language | Runtime | Peak RSS | Release rebuild | Stripped binary |
|---|---:|---:|---:|---:|
| **Clack 0.12.1** | **10.9 ms** | **1.9 MiB** | **28.3 ms** | **68.2 KiB** |
| Rust LTO | 26.5 ms (2.4× slower) | 2.1 MiB | 1,668 ms (59× slower) | 344 KiB (5× larger) |
| Go | 91.7 ms (8.4× slower) | 12.1 MiB | 131 ms (4.6× slower) | 2.5 MiB (38× larger) |
| Node.js | 122 ms (11× slower) | 47.7 MiB | — | — |
| Python | 121 ms (11× slower) | 17.4 MiB | — | — |

- **Fastest or tied in 23 of 23 benchmarks:** First in 22 of 23 programs and level with C (within 1%) in 1 against C, Rust, Go, and Swift on CPU time (behind in 0), with small release binaries from 35 KB on Apple silicon.
- **Instant compiles:** A cold compile finishes in **20 ms** (vs. 38 ms in C and 64 ms in Rust).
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
