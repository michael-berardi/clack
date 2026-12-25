# Clack

Clack is a small, compiled programming language. You write what a function needs and what it promises next to its code, and the compiler tries to prove it.

[Website](https://paretocybernetics.com/projects/clack/) · [Guide](docs/guide.md) · [Examples](examples) · [Releases](https://github.com/michael-berardi/clack/releases) · [Changelog](CHANGELOG.md)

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

This prints "7 left". Clack also proves that the result is never negative. Tests only cover the cases you thought of; a proof covers all of them. If you ask for 30 when only 10 are left, the check refuses the program and points at the line.

The syntax is close to Rust's. Memory is managed for you without a garbage collector, and programs come out fast and small: [the one we measured](#speed) is 103 KB, against 352 KB in Rust. Clack is not yet 1.0, so a new release can change the language.

## Install

You need a C compiler, `make` and Git. On a Mac, Apple's Command Line Tools include all three.

```sh
git clone https://github.com/michael-berardi/clack.git
cd clack
make install PREFIX="$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
clack doctor
```

macOS on Apple silicon, Linux on arm64 and x86-64, and programs for Windows 11 are tested. [More about installing](docs/guide.md#install)

## Your first program

```sh
clack new shop
cd shop
clack run
```

This prints "Hello, Clack!". Put the example above in `src/main.clack`:

```sh
clack run
clack verify --strict
```

The [guide](docs/guide.md#your-first-program) continues from here.

## What it catches

**Before the program runs:** using a value you gave away, changing something that other code is still reading, leaving out a case, and treating a missing value as if it were there.

**While it runs:** number overflow, reading past the end of a list, dividing by zero and broken promises. These checks stay on in finished builds, except where Clack proves that the problem cannot happen.

A proof covers the promises you wrote, not everything you meant. [What "verified" means](docs/guide.md#what-verified-means)

## Tests that look for you

Give a test a parameter, and Clack makes the input. When one fails, you see the smallest that does. Threads can be tested in hundreds of different orders, and the one that fails can be repeated. [Tests and benchmarks](docs/testing.md)

`clack lsp` shows errors, types and what is proved in [your editor](editors/README.md) as you type. The same code also builds as [WebAssembly](docs/wasm.md).

## Speed

One small program reads a bit of data, writes it back in a fixed order and computes a checksum, 50,000 times:

| | Time | Memory | Program size |
|---|---:|---:|---:|
| Clack | 13 ms | 2.0 MB | 103 KB |
| Rust | 27 ms | 2.2 MB | 352 KB |
| Go | 99 ms | 12.6 MB | 2.7 MB |
| Node.js | 129 ms | 49.5 MB | |
| Python | 129 ms | 18.0 MB | |

A one-line program builds from nothing in 22 ms, against 42 ms in C and 71 ms in Rust.

Measured with Clack 0.9.0 on one Apple silicon Mac. The program in the table uses Clack's built-in functions. In 23 others, against C, Rust, Go, Swift and Blood, Clack is the fastest in 13 and level with the fastest, within 3%, in 6 more. Blood and C are 3 to 5% ahead at sorting numbers, and C 16 and 43% in two programs with decimal arithmetic. [Method and all results](docs/guide.md#measured)

## Packages

```sh
clack add args
```

Nothing in a package runs when you add it, and altered content is refused. There are [17 so far](docs/packages.md#whats-there), from command-line flags to SQLite.

A first install of 200 packages from a registry on the same computer takes 52 ms. Bun, the next fastest of the six others we measured, takes 211 ms. [How packages work and all results](docs/packages.md)

## Learn more

- [What is missing](docs/guide.md#scope-and-limits) compared with Rust
- [Language summary](skills/clack/SKILL.md), also written for coding agents
- [How the compiler works](docs/ARCHITECTURE.md)
- [Clack and Rattle](docs/RATTLE_COMPARISON.md), the language it is based on
- [Contributing](CONTRIBUTING.md) and [Security](SECURITY.md)

## Privacy

- Clack has no telemetry, and your source code never leaves your computer.
- It only uses the network to get packages that your project uses.
- Build results and packages are kept in one cache folder you can empty at any time.
- [PRIVACY.md](PRIVACY.md) has the details.

## License

[Apache 2.0](LICENSE). Clack is derived from Anthropic's [Rattle](https://github.com/anthropics/rattle) and from AnTT; see [NOTICE](NOTICE). It is part of [Pareto Cybernetics](https://paretocybernetics.com/projects/clack/).
