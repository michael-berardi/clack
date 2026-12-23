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

This prints "7 left". Clack also proves that the result is never negative. Tests only cover the cases you thought of; a proof covers all of them. If you ask for 30 when only 10 are left, the check refuses the program and points at the line. If you skip the check and run the program, it stops before the subtraction.

The syntax is close to Rust's. Memory is managed for you without a garbage collector, and programs come out fast and small: [the one we measured](#speed) is 53 KB, against 352 KB in Rust. Clack is not yet 1.0, so a new release can change the language.

## Install

You need a C compiler, `make` and Git. On a Mac, Apple's Command Line Tools include all three.

```sh
git clone https://github.com/michael-berardi/clack.git
cd clack
make install PREFIX="$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
clack doctor
```

The last command checks that Clack found everything it needs. macOS and Linux on arm64 are tested. Windows is not tested yet. [More about installing](docs/guide.md#install)

## Your first program

```sh
clack new shop
cd shop
clack run
```

This prints "Hello, Clack!". Now put the example above in `src/main.clack` and check it:

```sh
clack run
clack verify --strict
```

The [guide](docs/guide.md#your-first-program) continues with tests, a mistake for Clack to catch, and a finished build.

## What it catches

**Before the program runs:** using a value you gave away, changing something that other code is still reading, forgetting to finish with something you marked as needing it, leaving out a case, and treating a missing value as if it were there.

**While it runs:** number overflow, reading past the end of a list, dividing by zero and broken promises. Clack leaves out a check only when it can prove the problem cannot happen. The other checks stay on in finished builds.

A proof covers the promises you wrote, not everything you meant. [What "verified" means](docs/guide.md#what-verified-means)

## Speed

One small program reads a bit of data, writes it back in a fixed order and computes a checksum, 50,000 times:

| | Time | Memory | Program size |
|---|---:|---:|---:|
| Clack | 15 ms | 2.0 MB | 53 KB |
| Rust | 33 ms | 2.2 MB | 352 KB |
| Go | 102 ms | 13.2 MB | 2.7 MB |
| Node.js | 120 ms | 50.0 MB | |
| Python | 139 ms | 18.1 MB | |

Measured with Clack 0.5.3 on one Apple silicon Mac. It is a single program that uses Clack's built-in data and checksum functions, so other programs will compare differently. Clack is not always first: a one-line program takes longer to build from nothing than in Rust or C. [Method and all results](docs/guide.md#measured)

## What is missing

Clack has no package manager yet, and some features you may know from Rust are missing. [The full list](docs/guide.md#scope-and-limits)

## Learn more

- [Language summary](skills/clack/SKILL.md), also written for coding agents
- [How the compiler works](docs/ARCHITECTURE.md)
- [Clack and Rattle](docs/RATTLE_COMPARISON.md), the language it is based on
- [Contributing](CONTRIBUTING.md) and [Security](SECURITY.md)

## Privacy

- The compiler makes no network requests and has no telemetry.
- Building, testing and proving happen on your computer, without an AI model.
- Build results are kept in one cache folder that you can empty at any time.
- [PRIVACY.md](PRIVACY.md) has the details.

## License

[Apache 2.0](LICENSE). Clack is derived from Anthropic's [Rattle](https://github.com/anthropics/rattle) and from AnTT; see [NOTICE](NOTICE). It is part of [Pareto Cybernetics](https://paretocybernetics.com/projects/clack/).
