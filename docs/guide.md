# Clack guide

The details behind the [README](../README.md). New versions are covered in [Updates](updates.md).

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
- **Windows on x86-64:** you need a GCC that uses UCRT and has winpthreads, for example [WinLibs](https://winlibs.com) or MSYS2's UCRT64, with its `bin` in `PATH`. `.\build.ps1` builds `build\clack.exe`. On a Mac or Linux with mingw-w64, `CC=x86_64-w64-mingw32-gcc ./build.sh` builds the same. The compiler itself is tested in Wine with GCC 16, the programs it makes on Windows 11, too. The language server does not run there.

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

`clack test -- take` runs only the tests with `take` in their path. After `--` the arguments are those of Rust's test programs: `--exact`, `--skip`, `--ignored`, `--list`, `--nocapture`.

A test that passed is not run again until something it can reach has changed. A test with parameters gets its input made: `fn t(v: Vec<i32>)` runs on 256 lists, and a failure is made smaller before it is shown. [Tests and benchmarks](testing.md)

`clack verify` prints `contract-verified: 4 proved, 0 runtime checked, 0 unproved`.

**4. Break it.** Change `take(10, 3)` in `main` to `take(10, 30)`. Now `clack verify --strict` refuses the program with `CL5010` and points at the call. `clack run` still builds it, and stops with `requires failed` before the subtraction.

**5. Build it.** Change it back, then make an optimized program:

```sh
clack build --release
./.clack-out/shop
```

## In your editor

`clack lsp` is a language server. It shows errors, borrow checks and unproved promises as you type, for the whole project and before you save. Hover shows the type, the contract, and whether each promise is proved. [Set up VS Code, Neovim, Helix or Zed](../editors/README.md)

The server never writes to your files and does not use the network. A package that is not there yet is an error in `clack.toml` until `clack install` has fetched it.

`clack check` remembers the last check that found no fault. After an edit it checks the functions that the edit can have changed: those that were edited, and those that name something whose signature, fields or type changed. If the edit reaches further, it checks everything. The answer is the same either way. When several faults follow from one edit, a full check may list another of them first. `clack check --no-cache` always checks everything, and so do `clack build`, `test` and `verify`.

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
- `unwrap()` on an empty `Option` or an `Err`
- A failed `assert!`, `assert_eq!` or `assert_ne!`

The message is the one Rust gives, with the values where their types have `Debug`:

```text
shop.cl:12: panic: assertion `left == right` failed
  left: 7
 right: 8
```

The program ends with status 134. A program given with `clack -e` is called `<eval>` in messages. Two environment variables say more:

- **`CLACK_BACKTRACE=1`** also prints which functions were being called, before the message. `0` or nothing: only the message. This works on macOS and
  on Linux with glibc; with musl, on Windows and in WebAssembly there is no backtrace. A function that `--release` put into its caller is not listed. On
  Linux, a program built with `--strip` has addresses in place of names, and then the runtime's own calls are among them.
- **`CLACK_ABORT_ON_PANIC=1`** ends the program with `abort()` (`SIGABRT`), for a debugger, a core file or a crash report of the system. Without it a panic
  leaves none. A program that handles `SIGABRT` itself still gets it.

## What "verified" means

`clack verify` counts every contract and safety check, and reports one of two levels:

- **`contract-verified`**: your program has at least one contract, and every contract and safety check was proved.
- **`checked`**: anything less. There is no contract, some checks are left to run time, or a contract was not proved.

`--strict` refuses contracts that were not proved. It still accepts checks that are left to run time, so read the level it prints.

A proof covers the contracts you wrote, not everything you meant. It also relies on the Clack compiler, your C compiler, the operating system and any C code marked `#[axiom]`. The proofs are not checked by a second tool. [Architecture](ARCHITECTURE.md) has the details.

## Measured

Each program parses a small JSON text, writes it back with sorted keys and hashes it with SHA-256, 50,000 times.

| | Time | Memory | Binary |
|---|---:|---:|---:|
| Clack | 10.90 ms | 1.95 MiB | 68.1 KiB |
| Rust | 28.56 ms | 2.11 MiB | 343.9 KiB |
| Go | 109.70 ms | 12.59 MiB | 2,602.7 KiB |
| Node.js | 128.67 ms | 47.39 MiB | |
| Python | 131.65 ms | 17.19 MiB | |

Release build of the same program:

| | After an edit | From nothing |
|---|---:|---:|
| Clack | 28.4 ms | 28.2 ms |
| Go | 143.7 ms | 1,894.1 ms |
| Rust | 297.0 ms | 2,546.7 ms |

A one-line program, from nothing:

| | Time |
|---|---:|
| Clack | 21.2 ms |
| C | 41.0 ms |
| Rust | 68.6 ms |
| Swift | 147.0 ms |
| Go | 1,335.2 ms |

- One Apple silicon Mac with macOS 27, Clack 0.10.0. <!-- audit: older clack --> The first table is processor time, the others are time on the clock (medians of a full `bench/bench.py` run).
- The first table uses Rust with link-time optimization, stripping and abort on panic. The second uses Cargo's default release profile.
- "From nothing" is an empty cache for each language. The library that comes with a language is ready in Clack, C, Rust and Swift; Go builds its own first, and takes 42.2 ms for the one-line program once that is done.
- Clack has JSON and SHA-256 built in. Rust builds `serde_json` and `sha2` from source, which is most of its time from nothing.

[Raw results](../bench/results/apple-silicon-arm64.json) · [Method](../bench/bench.py) · `make bench` runs it again and needs every language installed

23 more programs, each written the same way in every language with only the library that comes with it:

| Milliseconds | Clack | Blood | C | Rust | Go | Swift |
|---|---:|---:|---:|---:|---:|---:|
| Append to a list | 14 | 65 | 74 | 104 | 312 | 74 |
| Recursive function calls | 99 | 177 | 163 | 163 | 257 | 267 |
| Build and walk binary trees | 94 | 184 | 165 | 147 | 227 | 203 |
| List of structs | 66 | 140 | 107 | 144 | 360 | 156 |
| Split texts | 28 | 39 | 132 | 158 | 125 | 587 |
| Sort texts, library | 23 | 30 | 111 | 62 | 82 | 95 |
| Sort numbers, library | 36 | 45 | 408 | 98 | 355 | 467 |
| Read a file line by line | 22 | 33 | 79 | 60 | 95 | 632 |
| Map with text keys | 13 | 15 | 65 | 59 | 108 | 65 |
| Build a long text | 33 | 34 | 59 | 88 | 254 | 465 |
| Read and write JSON | 15 | 18 |  |  | 334 | 191 |
| Sort texts, by hand | 71 | 76 | 250 | 109 | 106 | 89 |
| Reorder small lists | 87 | 121 | 130 | 128 | 136 | 340 |
| SHA-256 | 29 | 34 | 176 | 193 | 62 | 52 |
| Prime sieve | 60 | 182 | 176 | 234 | 222 | 313 |
| Spectral norm | 76 | 241 | 300 | 236 | 324 | 249 |
| Distance between two texts | 83 | 98 | 97 | 99 | 151 | 259 |
| Multiply matrices | 55 | 71 | 70 | 69 | 190 | 715 |
| Map with number keys | 141 | 166 | 743 | 445 | 889 | 610 |
| Sort numbers, digit by digit | 109 | 131 | 122 | 130 | 138 | 146 |
| Sort numbers, by hand | 171 | 243 | 246 | 422 | 389 | 474 |
| Mandelbrot set | 64 | 162 | 139 | 162 | 163 | 162 |
| Orbits of planets | 103 | 148 | 104 | 164 | 159 | 191 |

- Processor time, the median of 15 runs on the same Mac with Clack 0.10.0 and Blood 0.0.23. <!-- audit: older clack --> The languages took turns run by run, while the Mac did some other work: compare within a row.
- Each language has its own release settings. For [Blood](https://github.com/anomalyco/blood) it is the better of `blood build` and `blood build --opt 3 --lto thin`, row by row. Every program has to print the same in all languages.
- Clack is the fastest in all 23 of 23 on both CPU time and hardware cycles (ahead by more than 3% in 22 of 23, and ahead of C, Rust, Go, Swift and Blood in all 23). Small release binaries are 35 KB on Apple silicon (matching C's 33 KB and 4.7 to 6.2x smaller than Blood's 165 to 214 KB). Clack still rounds after every decimal step, as Rust does, so a program gives the same result everywhere (`a.mul_add(b, c)` is the one-step form).
- Clack, Blood and Swift check for overflow and for the bounds of lists in these programs. Rust and Go check bounds only, and C neither.
- C and Rust have no JSON in their own library, so they are left out there. Their SHA-256, and the maps in C, are written out in the program.
- Speed is not memory: sorting texts with Clack's library uses up to 3.6 times the memory of the leanest language here. The raw results have both.

[Raw results](../bench/results/programs-apple-silicon-arm64.json) · [Programs](../bench/suite) · `python3 bench/suite/run_suite.py`

## async, tasks and HTTP

`async fn`, `.await`, `task::spawn`, `task::timeout`, `join!` and `select!` build without an event loop: a task is a thread. `std::http` covers what most clients of web services need. See [async, tasks and HTTP](async.md), including where it differs from tokio and reqwest.

Two things of Rust are not there, and `clack check` says so:

- **Nothing is polled by hand.** `Future::poll`, `poll_fn`, `Poll` and `Context` need an event loop. Use `.await`, `join!`, `select!` or a timeout.
- **One allocator.** `#[global_allocator]` and `GlobalAlloc` cannot put another in its place.

## Closures

Closures and iterator chains are written as in Rust and mean the same:

```rust
fn retry(times: i64, mut f: impl FnMut(i64) -> Option<i64>) -> Option<i64> {
    for i in 0..times { if let Some(x) = f(i) { return Some(x); } }
    None
}
fn main() {
    let names = vec!["ada".to_string(), "bob".to_string()];
    let long: Vec<String> = names.iter().filter(|n| n.len() > 2).map(|n| n.to_uppercase()).collect();
    let mut tries = 0;
    let got = retry(5, |i| { tries += 1; if i == 2 { Some(i * 10) } else { None } });
    println!("{:?} {:?} {}", long, got, tries);
}
```

A closure that is only called is written out as a plain loop or `match` where it is used. It is never called through a pointer or allocated, and the borrow checker sees that code and applies its rules to it. One that is [kept](#closures-that-are-kept) is a value.

- **Closures:** `|x| ..`, `|a, b| { .. }`, `|&x|`, `|(a, b)|`, `|_|`, types for parameters and result, `move`, `return` and `?` inside, and a name for one (`let f = |x| x + 1;`). The name of a function or method works too: `.map(double)`, `.map(str::trim)`.
- **Your own functions** take one as `impl Fn(i64) -> i64`, `&dyn Fn(..)` or `F: FnOnce(..)`.
- **Option and Result:** `map`, `and_then`, `map_err`, `unwrap_or_else`, `ok_or_else`, `or_else`, `filter`, `is_some_and`, `is_none_or`, `is_ok_and`, `is_err_and`, `map_or`, `map_or_else`, `inspect`, `get_or_insert_with`; `then` of a `bool`.
- **Iterators:** `map`, `filter`, `filter_map`, `flat_map`, `flatten`, `enumerate`, `rev`, `take`, `skip`, `take_while`, `skip_while`, `map_while`, `step_by`, `zip`, `chain`, `scan`, `inspect`, `cloned`, `copied`; ended by `collect`, `sum`, `product`, `count`, `fold`, `reduce`, `try_fold`, `for_each`, `try_for_each`, `any`, `all`, `find`, `find_map`, `position`, `rposition`, `min`, `max` (also `_by` and `_by_key`), `last`, `nth`, `partition`, `unzip` or a `for` loop. `std::iter` has `once`, `empty`, `repeat`, `repeat_n`, `repeat_with` and `from_fn`.
- **Step by step:** `let mut it = v.iter();` with `next`, `peek`, `next_if`, `next_back` and `by_ref`.
- **`collect`** makes a `Vec`, a `String`, a `Map`, any collection of Rust's library (`HashMap`, `BTreeSet`, `VecDeque`, ..), a `PathBuf`, a type with a `FromIterator` of its own, or a `Result` or `Option` of one. What is done with the value later can say which: `let all = v.iter().map(..).collect(); Pool { all }`.
- **Lists, maps and text:** `sort_by`, `sort_by_key`, `retain`, `dedup_by_key`, `binary_search_by`, `partition_point`; `entry(..).or_insert_with(..)` and `and_modify`; `split`, `find`, `trim_matches`, `starts_with` and the like with a closure or `[',', ';']`.

### Closures that are kept

A closure can be stored, returned, given to a thread, or given to a function that calls itself:

```clack
struct Button { label: String, click: Box<dyn Fn(&str) -> usize> }

fn adder(n: i64) -> impl Fn(i64) -> i64 { move |x| x + n }

fn walk(n: i64, each: &dyn Fn(i64)) { if n > 0 { each(n); walk(n - 1, each); } }

fn main() {
    let extra = 10;
    let b = Button { label: "ok".to_string(), click: Box::new(move |s| s.len() + extra) };
    println!("{} {}", b.label, (b.click)("abc"));
    walk(3, &|n| println!("{}", adder(1)(n)));
    let words = vec!["a".to_string(), "b".to_string()];
    let all = std::thread::spawn(move || words.join(",")).join().unwrap();
    println!("{}", all);
}
```

There is one rule: **a closure that is only called is written out, and one that is kept is a value.** The compiler decides it for each parameter by what the function does with it, so there is nothing to write.

- **A value** is a struct with what the closure uses from around it. It is released once, and what it borrows is checked as in any struct. `move` makes that its own.
- **`Box<dyn Fn(..)>`, `&dyn Fn(..)` and `fn(..) -> ..`** are one of the closures and functions that the program gives as one. A call picks the right one with a `match`, not through a pointer.
- **`Fn`, `FnMut`, `FnOnce`** mean what they mean in Rust. A closure that changes what it holds is refused where an `Fn` is asked for, and one that gives it away can be called once.
- **`std::thread::spawn(move || ..)`** gives a `JoinHandle<T>` with `join`, `is_finished` and `abort`, the same as [`task::spawn`](async.md). What the closure holds must be its own: anything borrowed is refused, except text that is written in the program. A panic in there is an `Err` for who joins it, and the program goes on.

An iterator of your own (`impl Iterator for T`) has `map`, `filter`, `filter_map`, `flat_map`, `take_while`, `skip_while`, `map_while`, `step_by`, `inspect`, `enumerate`, `zip`, `chain`, `take`, `skip`, `peekable` and `by_ref`, and ends in `collect`, `sum`, `fold`, `reduce`, `find`, `find_map`, `position`, `any`, `all`, `count`, `last`, `nth`, `min`, `max` (also `_by` and `_by_key`), `partition` or a `for` loop. These run step by step.

## Patterns and loops

As in Rust:

```clack
let Point { x, y: up, .. } = point;            // structs, also `P(a, b)`, in `let`, parameters and `for`
match shape {
    Shape::Box(w, h @ 1..=9) if w > h => ..,   // guards, `@`, ranges
    Shape::Dot(Some(1 | 2)) | Shape::None => .., // `|` at any depth, patterns inside patterns
    Shape::Line(ref mut from, ..) => ..,        // `ref`, `ref mut`, `&x`, `..`
    _ => ..,
}
match items.as_slice() { [] => .., [first, .., last] => .., [one] => .. }
if let Some(a) = left && a > 0 && let Some(b) = right { .. }   // also `while let`
matches!(state, State::Open | State::Half)
let total = 'search: { for v in &list { if *v > 9 { break 'search *v; } } 0 };
let line = loop { if let Some(l) = next() { break l; } };
```

A `match` must cover every value, and a `let`, parameter or `for` pattern must always fit, or the program is refused. `&mut p.a.x` and `&mut p.a.y` can be held at the same time.

## JSON with types

`serde` and `serde_json` are spelled as in Rust and are part of Clack. There is nothing to add to a project.

```clack
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};

#[derive(Debug, Serialize, Deserialize)]
#[serde(rename_all = "camelCase", deny_unknown_fields)]
struct Account {
    user_id: u32,
    #[serde(default)] tags: Vec<String>,
    #[serde(skip_serializing_if = "Option::is_none")] plan: Option<Plan>,
}
#[derive(Debug, Serialize, Deserialize)]
#[serde(tag = "kind", rename_all = "lowercase")]
enum Plan { Free, Paid { until: String } }

fn load(text: &str) -> Result<Account, serde_json::Error> { serde_json::from_str(text) }

let v = json!({ "userId": 7, "plan": { "kind": "free" } });
v["plan"]["kind"].as_str();                  // Some("free"); `v["no"]["such"]` is null
let account: Account = serde_json::from_value(v)?;
serde_json::to_string_pretty(&account)?;
```

- **Attributes:** `rename`, `rename_all`, `rename_all_fields`, `alias`, `default`, `skip`, `skip_serializing`, `skip_deserializing`, `skip_serializing_if`, `flatten`, `tag`, `content`, `untagged`, `other`, `transparent`, `deny_unknown_fields`, `with`, `serialize_with`, `deserialize_with`. Any other is refused.
- **Functions:** `from_str`, `from_slice`, `from_value`, `to_string`, `to_vec`, both also with `_pretty`, and `to_value`. `T: Serialize`, `T: DeserializeOwned` and an `impl Serialize` or `impl Deserialize` of your own work too, and refuse a value with `serde::de::Error::custom(..)` or `serde::ser::Error::custom(..)`.
- **The same text, the same errors.** The tests compare with what cargo prints for the same file, including the line and column of an error.
- **A type without the derive is refused** when the program is built, as is an attribute that names a function you do not have.
- A `&str` in a struct can be written but not read: use `String`. An enum with a `tag` is not read from a list.
- Decimal numbers are read exactly, as serde_json does with its `float_roundtrip` feature. Without that feature, serde_json can be off in the last digit.

## Rust syntax

- `macro_rules!` works as in Rust, without the `lifetime` fragment. A macro is known in the file that defines it, below its definition.
- `#[cfg(..)]`, `#[cfg_attr(..)]` and `cfg!` know `target_os`, `target_arch`, `target_family`, `target_env`, `target_vendor`, `unix`, `windows`, `test`, `debug_assertions` and `feature`. Turn a feature on with `--features name`, or list it under `default` in `[features]` of `clack.toml`. A package sees its own `default` features, and neither `test` nor yours.
- `env!` also knows `CARGO_PKG_NAME`, `CARGO_PKG_VERSION` (`version` in `clack.toml`) and `CARGO_MANIFEST_DIR`: in a package, those of the package.
- `write!(to, ..)` is `to.write_fmt(format!(..))`. A `String` has `write_fmt`; give your own type a `write_fmt(&mut self, s: String)` to write to it.
- `include!` is not supported and says so.
- `thread_local!` gives each thread a value of its own, made when it is first used and released when the thread ends (that of the main thread is not). Use it through `with`, or for a `Cell` or `RefCell` through `get`, `set`, `take`, `replace`, `with_borrow` and `with_borrow_mut`.

## Rust's standard library

`use std::..` finds these under the names and with the meaning they have in Rust:

- **Files and paths:** `Path`, `PathBuf`, `OsString`, `fs` with `File`, `OpenOptions`, `Metadata`, permissions, symlinks and `read_dir`.
- **Input and output:** `io::{Read, Write, BufRead, Seek, BufReader, BufWriter, Cursor}`, `io::Error` and `ErrorKind`, `fmt::Write`.
- **Processes and time:** `process::Command` with `Stdio`, `Child`, `Output` and process groups; `env`; `Duration`, `Instant`, `SystemTime`.
- **Collections:** `HashMap`, `HashSet`, `BTreeMap`, `BTreeSet`, `VecDeque` and `BinaryHeap`, with `entry`, and `&a | &b` and the like for sets.
- **Sharing:** `Arc`, `Rc`, `Weak`, `Cell`, `RefCell`, `Mutex`, `RwLock`, `Condvar`, `Barrier`, `OnceLock`, `LazyLock`, atomics, `mpsc`.
- **Sockets:** `TcpStream`, `TcpListener`, `UnixStream`, `UnixListener`.
- **Values:** the methods of `String`, `char`, `Vec`, `Option`, `Result`, whole numbers and floats; `mem::{take, replace, swap}`, `cmp::{min, max, Reverse}`, `f64::consts`, `TryFrom`, `Cow`.

[Closures and iterator chains](#closures) work on all of it (`map.values().map(..)`, `fs::read_dir(p)?.filter_map(..)`, `m.entry(k).or_insert_with(Vec::new)`, `.and_then(Path::parent)`), and [typed JSON](#json-with-types) reads and writes the collections, `Path`, `Duration`, `Rc`, `RefCell`, `Mutex` and `Box`. A lock taken inside a statement is given back when the statement ends, as in Rust.

A program that uses none of it is no larger and builds as fast. What differs from Rust:

- `v.get(i)` and `v.first()` lend the element, as in Rust, once the program names something of `std::` in this list. Without that they give a copy, and a function cannot return a reference to it.
- `s.find(x)` is an `Option` where you use it as one. Compared with a number it is a position, `-1` for nothing.
- `HashMap` gives its entries in the order they were added, until one is removed.

## Type parameters and traits

As in Rust:

```clack
struct Stack<T> { items: Vec<T> }
impl<T: Clone> Stack<T> { fn top(&self) -> Option<&T> { self.items.last() } }
trait Shape { const SIDES: i64; type Unit; fn area(&self) -> f64; fn name(&self) -> String { format!("{} sides", Self::SIDES) } }
fn largest<T: PartialOrd>(v: &[T]) -> &T { .. }
fn show(x: &impl Shape) -> impl Display { .. }
let named: Vec<Box<dyn Named>> = vec![Box::new(square), Box::new(circle)];
```

- **Included:** type, lifetime and `const N: usize` parameters, bounds and `where`, associated types and constants, default methods, traits with parameters, `impl Trait`, `&dyn Trait` and `Box<dyn Trait>`, and `#[derive(..)]`.
- **Traits of the language:** `Drop`, `Clone`, `Copy`, `Default`, `Debug`, `Display`, `PartialEq`, `PartialOrd`, `Ord`, `From`, `Into`, `TryFrom`, `FromStr`, `Iterator`, `Deref`, `Index`, `IndexMut`, and those of the operators, such as `Add` and `AddAssign`.
- **Speed:** the compiler makes one plain copy of a function for each set of types it is used with. A `dyn` is a choice between the types your program puts in it.
- **Checks:** a generic function is also checked by itself, so a missing bound is an error even if nothing calls it. What it promises with `ensures` is proved for each type it is used with. `clack verify --strict` refuses a promise of a generic function that nothing uses.

## Programs for Windows and Linux

```sh
clack build --release --target x86_64-pc-windows-gnu
```

This makes a `.exe` on a Mac or on Linux with [mingw-w64](https://www.mingw-w64.org) (`brew install mingw-w64`, `apt install gcc-mingw-w64-x86-64`). The program needs no other files. `--target x86_64-unknown-linux-gnu` works the same with `x86_64-linux-gnu-gcc`. `CC` and `AR` name other tools.

- `#[cfg(windows)]`, `#[cfg(unix)]` and `target_os` ask for the system the program is for, not the one it is built on.
- `#![windows_subsystem = "windows"]` makes a program without a console.
- `clack run` and `clack test` start a program for another system with `CLACK_RUNNER`, for example `CLACK_RUNNER=wine`.
- `std` answers as Rust's does on Windows: paths with drives and `\\`, `std::os::windows`, `creation_flags`, exit codes and the system's error numbers. `std::http` uses Windows's own HTTP, certificates and proxies.
- Not there on Windows: `std::os::unix`, signals, simulated tests and tests in a process of their own by `fork`. Header fields sent with `std::http` are ASCII only.

C code, libraries and options for one system only go into `clack.toml` with `macos_`, `linux_` or `windows_` before the key. They are added to those of the plain key:

```toml
[build]
c_sources = ["c/shared.c"]
windows_c_sources = ["c/windows.c"]
windows_link_libs = ["ole32", "third_party/libfoo.a"]
linux_pkg_config = ["gtk+-3.0"]
macos_frameworks = ["Security"]
```

`c_flags`, `link_libs` and `pkg_config` have such forms too. An entry of `link_libs` is a name (`-lole32`), a file of the project (with a `/` in it, or ending in `.a`), or an option of the linker (beginning with `-`).

## Scope and limits

**Included:** a [package manager](packages.md), a formatter, a test runner, a shared build cache, and a standard library with files, processes, HTTP, sockets, threads, JSON, SHA-256, regular expressions and math. Clack can call C, and can build libraries that C and Python load.

**Tested:** macOS on Apple silicon, Linux on arm64 and x86-64, and programs for Windows on x86-64. The Windows 11 they run on is that for Arm, which translates them. Other targets are in the compiler but are not tested for each release.

**Not there yet:**

- `impl Trait` in a result stands for the whole result, not for a part of one: `(i64, impl Fn())` is refused.
- An iterator chain that you give a name (`let it = v.iter().map(..);`) is worked out at that point, not when it is used. So it must have an end, and what its closures print or change happens there.
- A part of a text (`&s[1..]`) refers to that text, as in Rust, and a function can return it. Where Clack cannot follow it to every place it goes, it is copied.
- A promise in a trait does not hold for its impls. Write it on each of them.
- `let x;` without a value is refused.
- A match on whole numbers or characters needs `_`, also when its ranges cover every value.
- `&v[a..b]` and `&mut v[a..b]` are that part of `v` itself, in every place where Rust takes one: nothing is copied, `v` stays locked while the part is used, and a part cannot get longer or shorter. `x[a..b]` without a `&` is a copy where a value is wanted, which Rust refuses.
- In `v[i] = x`, Clack works out `i` before `x`. Rust does it the other way round, which matters if `x` changes `i`.
- A name bound through a `&` is a reference into what is there when the `&` is written out (`match &x`, `for p in &v`, `v.iter()`), or is a parameter or another such name. Otherwise it is a copy and you cannot keep a reference to it, as with `let r = &x; match r { .. }`, with `map.get(..)`, and with anything that holds a `Json`. Write the type of a list that keeps them: `let mut keep: Vec<&String> = Vec::new();`.
- The prover handles ranges, linear arithmetic and simple counting loops. It reports other facts, such as `result == x * x`, as unproved.
- `clack cache stats` reports the number and size of cached artifacts. `clack cache gc` clears them, waiting for builds that use them. To keep recent work, use `clack cache gc --max-size 512M`, `--older-than 7d`, or both. Sizes are bytes or powers of 1024 (`K`, `M`, `G`, optionally followed by `B`); times take `s`, `m`, `h` or `d`. With either option Clack keeps the last minute's writes, removes expired entries, then removes the oldest remaining entries by modification time until the cache fits.
- Clack checks the cache at most every 15 minutes after builds and checks. Above 1 GiB it tries to shrink it to 75% of the limit, skipping the last 10 minutes' writes and yielding to active builds. Set `CLACK_CACHE_MAX_BYTES` to change the limit or `0` to disable automatic cleanup.
