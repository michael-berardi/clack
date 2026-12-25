# Tests and benchmarks

Text for the guide, then lines for the changelog.

## Tests that get their input made

A test with parameters runs on many inputs, which Clack makes from the types:

```rust
#[test]
fn sorting_keeps_all(v: Vec<i32>) {
    let mut w = v.clone();
    w.sort();
    w.dedup();
    assert_eq!(w.len(), v.len());
}
```

```
FAIL sorting_keeps_all (46522000 ns)
  case 21 of 256, made smaller in 4 steps:
    v = [0, 0]
  again: clack test shop.cl -- sorting_keeps_all --exact --replay c1qNpyAQAAAQA
shop.cl:6: panic: assert_eq! failed
```

- **Types:** all integers, `f32`, `f64`, `bool`, `char`, `String`, `&str`, `Vec`, slices, arrays, tuples, `Option`, `Result`, `Box`, `Rc`, `Arc`, the maps and sets of `std::collections`, `VecDeque`, `BinaryHeap`, `Json`, and your own structs and enums made of these. Nothing has to be derived.
- **Input:** simple values and the ends of each range come first, then larger ones. Numbers and texts that stand in the code the test reaches are tried, too.
- **A failure** is a panic, a trap, a contract that does not hold, an `Err`, a process that ends, or a case that does not come to an end within a minute. It is made smaller before it is shown.
- **Few inputs:** when there are no more inputs than cases, as for two `bool`, each is tried once, and the line says `all 4 inputs`.
- **`requires`** says which inputs are meant: `fn t(n: u32, stock: u32) requires { n <= stock } { .. }`. Clack reads sums and comparisons of numbers and lengths in it and makes inputs that fit. If too few fit all the same, the test fails and says so.

Options go after `--`: `--cases N` (256 without it), `--seed N`, `--fuzz SECONDS` to search for that long with another seed each time, and `--replay TOKEN`. Without `--seed` a test makes the same inputs each time.

These tests need macOS or Linux.

## Contracts as tests

`clack test --contracts` does the same for each function of the program that has `requires` or `ensures`. You write no test:

```
PROVED clamp
PASS take (14248000 ns, 256 cases)
FAIL mid (36730000 ns)
  case 3 of 256, made smaller in 1 step:
    a = 1073741824
    b = 1073741824
  again: clack test shop.cl --contracts -- mid --exact --replay c1mXf2AICAgIAE
shop.cl:8: panic: integer overflow in i32 add
SKIPPED read: no value of type `File` can be made for `f`
```

`PROVED` means that Clack proved all of it when it built the program, so it is not run. A function that calls others, has a loop, or takes more than whole numbers and `bool` is always run, whatever was proved.

## Only what changed runs again

```
14 passed; 0 failed (13 unchanged, not run again)
```

A test that passed is not run again until something that it can reach has changed: a function, however deep, a constant, a type, a macro, a package, a file of `include_str!`, the compiler, or an option. When no test is left to run, nothing is compiled.

A test that can reach something outside of the program runs every time: a file, the clock, the environment, the network, another process, a thread, a lock, or a C function. `clack test -v` names what it is. A test that failed always runs again.

`clack test --no-cache` runs all. `-- --nocapture` does, too, for the tests it names.

## Side by side

Each test is a process of its own, and as many run at once as there are processors. What they print still comes in order. `-- --test-threads 1` runs one after another. A test marked `#[serial]` never runs beside another one.

## Benchmarks

```rust
use std::hint::black_box;

#[bench]
fn sorts() -> Vec<i64> {
    let mut v: Vec<i64> = (0..black_box(1000)).map(|x| (x * 7919) % 1009).collect();
    v.sort();
    v
}
```

```
sorts   median 2.85 us (2.79 us to 2.91 us at 99% confidence), 8 in 10 runs 2.72 us to 2.93 us, 2 allocations of 16.0 kB
```

Clack warms up and finds out how often to run it. What a benchmark returns counts as used. `clack bench -- sorts` runs only those with that in their name.

- `clack bench --save before` keeps the program. After a change `clack bench --compare before` runs the old and the new one in turns, and says `slower`, `faster`, or that no difference is shown. A machine that gets busy meanwhile slows down both.
- `--fail-on-regression` ends with 1 when one is slower. A difference below 1% is none.
- `clack bench --against "./other 10"` times the whole program in turns with any other command: time, processor time and memory. What follows `--` goes to your program.
- `--json` prints all numbers.

A comparison is made for each benchmark on its own, with 99% confidence. With a hundred of them, expect one now and then that is wrong.

Allocations are counted on macOS, and on Linux with glibc.

## Changelog

- `clack test` runs a test with parameters on made input, makes a failure smaller, and prints the command that repeats it.
- `clack test --contracts` tries every function with `requires` or `ensures`, without a test written for it.
- `clack test` does not run a test again when nothing it can reach has changed. When none has, it compiles nothing.
- Tests run side by side. `#[serial]` keeps one alone.
- `clack bench` warms up, shows a median with its confidence, and counts allocations. New: `--save`, `--compare`, `--fail-on-regression`, `--against`, and `--json` with all numbers.
- `clack test --json` has `cases`, `every_input`, `unchanged`, `replay`, `output` and `errors` where they apply.
