# Clack

Clack is a small, compiled systems language with memory safety and no garbage collector. You write what a function needs and promises next to its code, and the compiler tries to prove it.

[Website](https://paretocybernetics.com/projects/clack/) · [Releases](https://github.com/michael-berardi/clack/releases) · [Examples](examples) · [Changelog](CHANGELOG.md)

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

This prints `7 left`. `clack verify` proves that the result is never negative and that this call keeps the rule. The syntax is close to Rust's.

Clack is new and not yet 1.0. A release can change the language, so read the [changelog](CHANGELOG.md) before you update.

## Install

You need a C compiler (`clang` or `gcc`), `make` and `git`. Clack compiles through C, so it needs the C compiler after installation too.

Get the source with `git clone https://github.com/michael-berardi/clack.git`, then:

```sh
cd clack
make install PREFIX="$HOME/.local"
clack doctor
```

`$HOME/.local/bin` must be on your `PATH`. `clack doctor` shows which C compiler and linker Clack found.

- **macOS on Apple silicon:** [Releases](https://github.com/michael-berardi/clack/releases) also has a built archive with checksums. It is not notarized by Apple.
- **Linux:** programs that use `std::http` also need the libcurl development package.
- **Windows:** `.\build.ps1` builds `build\clack.exe`. Windows is not tested yet.

## Your first program

**1. Create a project and run it.**

```sh
clack new shop
cd shop
clack run
```

It prints `Hello, Clack!`.

**2. Write a program.** Put the example from the top of this page in `src/main.clack`, and add a test below it:

```rust
#[test]
fn takes_from_stock() {
    assert_eq!(take(10, 3), 7);
}
```

**3. Run, test and verify it.**

```sh
clack run
clack test
clack verify --strict
```

The last command prints `contract-verified: 4 proved, 0 runtime checked, 0 unproved`.

**4. Break it.** Change `take(10, 3)` in `main` to `take(10, 30)`. Now `clack verify --strict` refuses the program with `CL5010` and points at the call. `clack run` still builds it, and stops with `requires failed` before the subtraction.

**5. Build it.** Change it back, then make an optimized program:

```sh
clack build --release
./.clack-out/shop
```

## What it catches

This program does not compile, because `a` was given to `b`:

```rust
fn main() {
    let a = vec![1, 2, 3];
    let b = a;
    println!("{}", a.len());
}
```

**Refused when you compile**

- **Use after move.** A value you gave away is used again. `CL4003`
- **Conflicting borrows.** A value is changed while something else holds a reference to it. `CL4004`
- **Dangling references.** A reference outlives the value it points to. `CL4005`
- **Forgotten resources.** A `#[linear]` value is not used up on every path. `CL4001`
- **Writes without `mut`.** A variable is changed that was not declared as changeable. `CL3008`
- **Missing cases.** A `match` leaves out a variant. `CL3004`
- **Missing values.** There is no null. An `Option` cannot be used as the value inside it. `CL3003`
- **Possible panics.** A `#[total]` function contains an operation that might panic, and the compiler cannot prove it safe. `CL5011`
- **Unreviewed C functions.** An `extern "C"` function is not marked `#[axiom]`. `CL5003`
- **Hidden text.** The source contains invisible characters that reorder code on screen. `CL1002`

**Stopped when the program runs**

If the compiler cannot prove that one of these is impossible, it adds a check. The checks stay on in release builds. A failed check stops the program with the file and line.

- Integer overflow
- Index out of bounds
- Division by zero
- A broken `requires` or `ensures`
- `unwrap()` on an empty `Option`

## What "verified" means

`clack verify` counts every contract and safety check, and reports one of two levels:

- **`contract-verified`**: your program has at least one contract, and every contract and safety check was proved.
- **`checked`**: anything less. There is no contract, some checks are left to run time, or a contract was not proved.

`--strict` refuses contracts that were not proved. It still accepts checks that are left to run time, so read the level it prints.

A proof covers the contracts you wrote, not everything you meant. It also relies on the Clack compiler, your C compiler, the operating system and any C code marked `#[axiom]`. The proofs are not checked by a second tool. [Architecture](docs/ARCHITECTURE.md) has the details.

## Measured

Each program parses a small JSON text, writes it back with sorted keys and hashes it with SHA-256, 50,000 times.

| | Time | Memory | Binary |
|---|---:|---:|---:|
| Clack | 15.09 ms | 1.92 MiB | 51.5 KiB |
| Rust | 32.90 ms | 2.11 MiB | 343.9 KiB |
| Go | 102.38 ms | 12.58 MiB | 2,602.7 KiB |
| Node.js | 119.79 ms | 47.73 MiB | |
| Python | 138.65 ms | 17.25 MiB | |

Release build of the same program:

| | After an edit | From nothing |
|---|---:|---:|
| Clack | 61.0 ms | 530.2 ms |
| Go | 135.7 ms | 1,675.2 ms |
| Rust | 238.0 ms | 2,056.7 ms |

- Medians on one Apple silicon Mac with macOS 27, measured with Clack 0.5.3. Each figure is the lowest median of 8 complete runs, for every language alike.
- The first table uses Rust with link-time optimization, stripping and abort on panic. The second uses Cargo's default release profile.
- This is one small program that uses Clack's built-in JSON and SHA-256. It does not show how other programs compare.
- Clack is not always first. A one-line program takes 562.7 ms to build from nothing, against 73.0 ms for Rust and 41.3 ms for C.

[Raw results](bench/results/apple-silicon-arm64.json) · [Method](bench/bench.py) · `make bench` runs it again and needs every language installed

## Scope and limits

**Included:** a formatter, a test runner, a shared build cache, and a standard library with files, processes, HTTP, sockets, threads, JSON, SHA-256, regular expressions and math. Clack can call C, and can build libraries that C and Python load.

**Tested:** macOS and Linux on arm64. Other targets are in the compiler but are not tested for each release.

**Not there yet:**

- Your own functions and types cannot have type parameters. `Vec`, `Map`, `Option` and `Result` do.
- There are no closures and no trait objects (`dyn`).
- There is no package manager.
- Two fields of one struct can be borrowed at the same time, but not two fields of a struct inside it (`&mut p.a.x` with `&mut p.a.y`).
- A `match` or a loop over a `&` gives copies, so you cannot keep a reference to what it binds. Use the index: `&v[i]`.
- The prover handles ranges, linear arithmetic and simple counting loops. It reports other facts, such as `result == x * x`, as unproved.
- The build cache does not shrink by itself. `clack cache gc` empties it.

## Documentation

- [Language summary](skills/clack/SKILL.md): commands, syntax and standard library. It is also written for coding agents.
- [Examples](examples): contracts, a bank, JSON and SHA-256, and a library that C can call.
- [Architecture](docs/ARCHITECTURE.md): how the compiler works and what it trusts.
- [Clack and Rattle](docs/RATTLE_COMPARISON.md): what the language Clack is based on can prove, and when to use Clack.
- [Contributing](CONTRIBUTING.md) and [reporting a security problem](SECURITY.md).

## Privacy

- The compiler makes no network requests and has no telemetry.
- Building, testing and proving happen on your computer. No AI model or online service is used.
- The build cache stays in `~/.cache/clack/cas`.
- Evidence files, made only when you ask for them, contain the paths and hashes of your source files.
- Programs you write can use the network through `std::http` and `std::net`.

See [PRIVACY.md](PRIVACY.md).

## License

[Apache License 2.0](LICENSE). Clack is derived from and inspired by Anthropic's [Rattle](https://github.com/anthropics/rattle) and AnTT. [NOTICE](NOTICE) has the attribution.
