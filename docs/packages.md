# Packages

A package is a library that other projects can use. `clack` finds it, checks it, keeps it and compiles it. There is nothing else to install.

## Use a package

```sh
clack add args
```

This writes one line into `clack.toml` and the exact version into `clack.lock`. Then use it by its name:

```rust
fn main() {
    let mut p = args::Parser::new("shop", "Counts what is in stock.");
    p.flag("verbose", 'v', "Say more");
    // ...
}
```

Keep both files with your source. `clack build`, `run`, `test`, `check` and `verify` fetch what is missing; `clack install` only fetches.

| Command | What it does |
|---|---|
| `clack add NAME` | Uses the newest version. `NAME@1.4` asks for 1.4.0 or newer, below 2.0.0 |
| `clack add NAME --path ../x` | Uses a folder |
| `clack add NAME --git URL --rev REV` | Uses a Git repository at one commit |
| `clack remove NAME` | Stops using it |
| `clack update` | Takes newer versions that `clack.toml` allows |
| `clack outdated` | Shows what has a newer version |
| `clack tree` | Shows what needs what |
| `clack search WORDS` | Looks through names and descriptions |
| `clack vendor` | Copies every package from a registry or Git into `vendor/`, for builds without a network. Packages you use as a folder stay where they are |
| `clack publish --to FOLDER` | Puts your package into a registry |

`--locked` fails if `clack.lock` would have to change; use it where builds have to be repeatable. `--offline` uses no network.

## What's there

- [args](../library/args): Command-line flags, options and positional arguments, with help text and typo hints.
- [codec](../library/codec): URL-safe base64 and random (version 4) UUIDs.
- [color](../library/color): Terminal text styles that turn off for NO_COLOR and pipes, plus visible width and strip.
- [csv](../library/csv): Reads and writes CSV (RFC 4180) as rows of fields or as maps by the header line.
- [datetime](../library/datetime): Calendar time: local and UTC, RFC 3339, format and parse, durations, daylight saving.
- [glob](../library/glob): Shell and .gitignore style path patterns: * ? [a-z] ** {a,b}, filter and folder walk.
- [keychain](../library/keychain): Passwords and secrets in the macOS Keychain: read, save and delete by service and account.
- [libc](../library/libc): The C library's calls, constants and structs, named as in Rust's libc, for macOS and Linux on arm64 and x86_64.
- [model](../library/model): Model checking: every state of a small model of your design, shortest counterexamples, liveness, linearizability.
- [pty](../library/pty): Run a program on a pseudo-terminal: spawn, read, write, resize, exit status, signal the process group.
- [semver](../library/semver): Semantic Versioning 2.0.0: parse, print, compare, bump, compatibility, newest.
- [sodium](../library/sodium): Ed25519, X25519 and ChaCha20-Poly1305 from libsodium 1.0.23, built from its unchanged source.
- [sqlite](../library/sqlite): SQLite on the system library: open, bound parameters, rows, cached statements, transactions, errors with SQLite codes.
- [syscrypto](../library/syscrypto): Secure random bytes, SHA-256, HMAC, HKDF and base64url on the macOS system libraries.
- [sysinfo](../library/sysinfo): Processes, parents, command lines, memory, CPU and disk space.
- [toml](../library/toml): Reads TOML 1.0 text into a Json value and writes a Json object as TOML.
- [unixsocket](../library/unixsocket): Unix sockets with timeouts, exact reads and the identity of the peer.

Each folder has a README with its functions and what it does not do.

## How versions are chosen

- You write the oldest version that will do. `"1.4"` means 1.4.0 or anything newer before 2.0.0. `"0.3"` means 0.3.0 or anything newer before 0.4.0.
- Each package is there once for each major version, in the newest version that fits what is asked for. Two major versions of one package live side by side. So there is always an answer, and never a conflict to solve by hand.
- What `clack.lock` says stays, until you add, remove or update.
- A version like `2.0.0-rc.1` is only taken if someone asks for one of that release.

## What makes it safe

- **Nothing in a package runs when you add or build it.** There are no install scripts and no build scripts.
- **Every package is known by the SHA-256 of its content.** The lock holds it, and Clack checks it on every download and before every build. Altered content is refused.
- **A published version never changes.** Publishing other content under the same version is refused. A bad version can be withdrawn: nobody new gets it, and projects that have it in their lock keep working.
- **C code in a package reads only its own files and the system's headers.** Clack checks what the C compiler includes. This keeps builds repeatable; it is not a sandbox.
- **Registry addresses use HTTPS**, except on your own computer.

A package is still code that runs in your program. Read what you use. `clack verify` checks the contracts of packages too.

## Publish a package

A package is a folder with `clack.toml` and `src/lib.clack`. What is `pub` can be used by others.

```toml
[package]
name = "greet"
version = "1.0.0"
description = "Says hello in a few languages."

[dependencies]
```

```sh
clack publish --dry-run          # shows the files that would be in it
clack publish --to ../registry   # adds it to a registry
```

Before it publishes, Clack makes a small project that uses the finished package and builds it. What does not work there is not published, and neither is a file that looks like a key or a password.

## Registries

A registry is a folder of plain files. Any web server, a GitHub repository or a shared folder will do, and there is no server to run.

```text
names                         one line per package: its newest version, what it needs, what it is for
index/<name>                  one line per version
bundles/<name>-<version>.clackpkg
```

Set `CLACK_REGISTRY` to the address or the folder of yours, and `CLACK_REGISTRY_TOKEN` if it asks for one. Without them, Clack uses [the packages in this repository](../packages). To offer a package there, open a pull request that adds it with `clack publish --to packages`.

`names` holds the newest version of everything, so one request is enough to know what most projects need. A bundle is one file, the list of its paths and sizes and then the content. The compiler reads it as it is, and a computer keeps each version once for all projects. Only a package with C code is also unpacked, because the C compiler needs files.

The last line of `names` and of each index says how many lines there are, so a list that was cut off on the way is not taken for the whole. If a publish is interrupted, the registry keeps working, and publishing again finishes the job.

## Speed

A project that needs 200 packages in 10 layers. Every manager gets the same packages with the same source from a registry on the same computer, with its own defaults:

| | First install | With a lock file | Fetched before | Nothing to do | Add one | Choose versions |
|---|---:|---:|---:|---:|---:|---:|
| Clack | 51.6 | 44.9 | 4.4 | 4.6 | 11.8 | 9.8 |
| Bun | 211 | 184 | 41.9 | 14.9 | 38.9 | 35.1 |
| uv | 507 | 430 | 109 | 19.5 | 89.4 | 26.6 |
| Go | 352 | 292 | 175 | 31.6 | 23.6 | 38.1 |
| Cargo | 424 | 401 | 81.4 | 81.8 | 133 | 44.7 |
| pnpm | 557 | 676 | 107 | 22.6 | 74.1 | 49.7 |
| npm | 738 | 490 | 378 | 254 | 259 | 462 |

- **First install:** nothing is known yet. **With a lock file:** the lock is there, the packages are not. **Fetched before:** the packages are on this computer, the project folder is new. **Nothing to do:** everything is in place. **Add one:** one more package. **Choose versions:** only the lock is written.
- Medians of 10 runs on one Apple silicon Mac, in milliseconds. Clack 0.6.0, Bun 1.5.0, uv 0.13.5, Go 1.27.3, Cargo 1.97.0, pnpm 12.15.0 and npm 10.9.9. <!-- audit: older Clack -->
- A real registry is further away. With 20 ms added to every answer (5 runs), Clack is still first in all six: a first install takes 119 ms, against 311 ms with Bun, and adding one takes 51 ms, against 79 ms with Bun.
- What differs: Clack only checks and stores one file for each package, and other managers also unpack it or prepare it for their language. Part of the difference is that Clack asks for less.

[The benchmark](../bench/packages) · [Raw results](../bench/results/packages-apple-silicon-arm64.json), [with 20 ms](../bench/results/packages-20ms-apple-silicon-arm64.json)
