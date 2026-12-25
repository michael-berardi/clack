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

This prints "7 left". Clack also proves that the result is never negative. Tests only cover the cases you thought of; a proof covers all of them. If you ask for 30 when only 10 are left, the check refuses the program and points at the line. Run it anyway, and it stops before the subtraction.

The syntax is close to Rust's. Memory is managed for you without a garbage collector, and programs come out fast and small: [the one we measured](#speed) is 52 KB, against 352 KB in Rust. Clack is not yet 1.0, so a new release can change the language.

## Install

You need a C compiler, `make` and Git. On a Mac, Apple's Command Line Tools include all three.

```sh
git clone https://github.com/michael-berardi/clack.git
cd clack
make install PREFIX="$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
clack doctor
```

The last command checks the installation. macOS and Linux on arm64 are tested, Windows is not yet. [More about installing](docs/guide.md#install)

## Your first program

```sh
clack new shop
cd shop
clack run
```

This prints "Hello, Clack!". Put the example above in `src/main.clack` and check it:

```sh
clack run
clack verify --strict
```

The [guide](docs/guide.md#your-first-program) continues with tests and a finished build.

## What it catches

**Before the program runs:** using a value you gave away, changing something that other code is still reading, forgetting to finish with something you marked as needing it, leaving out a case, and treating a missing value as if it were there.

**While it runs:** number overflow, reading past the end of a list, dividing by zero and broken promises. Clack leaves out a check only when it can prove the problem cannot happen. The other checks stay on in finished builds.

A proof covers the promises you wrote, not everything you meant. [What "verified" means](docs/guide.md#what-verified-means)

## Tests that look for you

Give a test a parameter, and Clack makes the input: hundreds of values, with the awkward ones first. When one fails, you see the smallest that does. It can also run every function against its own promises, without a test at all.

Mistakes between threads are the hardest to repeat. A simulated test runs the threads in hundreds of different orders, shows the shortest one that fails step by step, and repeats it as often as you like. A test that passed runs again only when something it uses has changed. [Tests and benchmarks](docs/testing.md)

## In your editor, and in the browser

`clack lsp` shows errors, types and what is proved while you type, in VS Code, Neovim, Helix and Zed. [Set up your editor](editors/README.md) The same code also builds as [WebAssembly](docs/wasm.md) for browsers and Node.js.

## Speed

One small program reads a bit of data, writes it back in a fixed order and computes a checksum, 50,000 times:

| | Time | Memory | Program size |
|---|---:|---:|---:|
| Clack | 16 ms | 2.0 MB | 52 KB |
| Rust | 32 ms | 2.2 MB | 352 KB |
| Go | 98 ms | 12.9 MB | 2.7 MB |
| Node.js | 116 ms | 49.8 MB | |
| Python | 137 ms | 18.0 MB | |

A one-line program builds from nothing in 21 ms, against 40 ms in C and 70 ms in Rust. On Linux it is 10, 16 and 60 ms.

Measured with Clack 0.6.0 and 0.6.2 on one Apple silicon Mac. The program in the table uses Clack's built-in functions. In 22 others, Clack is the fastest in 18. C is ahead in four: by 1 to 3% in two, and by 10% and 33% in two with mostly decimal arithmetic. [Method and all results](docs/guide.md#measured) <!-- audit: older Clack -->

## Packages

```sh
clack add args
```

Nothing in a package runs when you add it, and altered content is refused. There are [16 so far](docs/packages.md#whats-there), from command-line flags and TOML to SQLite, the macOS Keychain and pseudo-terminals.

A first install of 200 packages from a registry on the same computer takes 52 ms. Bun, the next fastest of the six others we measured, takes 211 ms. [How packages work and all results](docs/packages.md)

## What is missing

Some features you may know from Rust are missing. [The full list](docs/guide.md#scope-and-limits)

## Learn more

- [Language summary](skills/clack/SKILL.md), also written for coding agents
- [How the compiler works](docs/ARCHITECTURE.md)
- [Clack and Rattle](docs/RATTLE_COMPARISON.md), the language it is based on
- [Contributing](CONTRIBUTING.md) and [Security](SECURITY.md)

## Privacy

- Clack has no telemetry, and your source code never leaves your computer.
- It only uses the network to get packages that your project uses. `--offline` forbids that too.
- Building, testing and proving happen on your computer, without an AI model.
- Build results and packages are kept in one cache folder you can empty at any time.
- [PRIVACY.md](PRIVACY.md) has the details.

## License

[Apache 2.0](LICENSE). Clack is derived from Anthropic's [Rattle](https://github.com/anthropics/rattle) and from AnTT; see [NOTICE](NOTICE). It is part of [Pareto Cybernetics](https://paretocybernetics.com/projects/clack/).
