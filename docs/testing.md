# Tests and benchmarks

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

A test that passed is not run again until something that it can reach has changed: a function, however deep, a constant, a type, a macro, a package, a file of `include_str!`, the compiler, or an option. When no test is left to run, nothing is compiled; when some are, only the code that they reach. So `clack test -- name` is quick in a large program, too.

A test that can reach something outside of the program runs every time: a file, the clock, the environment, the network, another process, a thread, a lock, or a C function. `clack test -v` names what it is. A test that failed always runs again.

`clack test --no-cache` runs all. `-- --nocapture` does, too, for the tests it names.

## Side by side

Each test is a process of its own, and as many run at once as there are processors. What they print still comes in order. `-- --test-threads 1` runs one after another. A test marked `#[serial]` never runs beside another one.

The usual Rust way to keep a few tests apart works too: a `static` lock with nothing in it, `static TURN: Mutex<()> = Mutex::new(());`, lets one test at a time past it, although each is a process of its own. `RwLock<()>`, those of `tokio::sync`, and one made in a `LazyLock` or by `get_or_init` do the same. A lock that has a value in it keeps only that value apart, and each test has its own.

## Tests of threads and tasks

```rust
#[test(simulated)]
fn counts() {
    let n = Arc::new(AtomicI64::new(0));
    let mut threads = Vec::new();
    for _ in 0..2 {
        let n = Arc::clone(&n);
        threads.push(thread::spawn(move || {
            let v = n.load(Ordering::SeqCst);
            n.store(v + 1, Ordering::SeqCst);
        }));
    }
    for t in threads { t.join().unwrap(); }
    assert_eq!(n.load(Ordering::SeqCst), 2);
}
```

This test goes well nearly every time, and the code is wrong. `clack test -- --schedules 300` finds it:

```
simulated test `counts` failed in interleaving 3 of 300: a panic at races.cl:22
shrunk from 3 to 1 choice that differs from the ordinary run
  step  task          does
     1  main          starts task 1  (races.cl:15)
     2                starts task 2  (races.cl:15)
     3                waits for the result of task 1  (races.cl:21)
     4  task 1        begins  (races.cl:15)
     5                loads atomic 1 (made at races.cl:9) -> 0  (races.cl:16)
        ----          task 1 could go on, but task 2 does
     6  task 2        begins  (races.cl:15)
     7                loads atomic 1 (made at races.cl:9) -> 0  (races.cl:16)
     ...
run it again: clack test -- --replay cs1-59ffbb85-2-1s2.2
```

| What you write | What it does |
|---|---|
| `#[test(simulated)]` | One interleaving, always the same, with a clock that jumps |
| `#[tokio::test(start_paused = true)]` | The same, as tokio's name for it |
| `#[test(simulated, schedules = 200)]` | 200 interleavings each time the test runs |
| `#[test(simulated, files)]` | `std::fs` goes to files in memory, empty at the start |
| `#[test(simulated, faults)]` | And with `--schedules`, some of its calls fail: no room, a read error, too many open files |
| `clack test -- --schedules N` | N interleavings by chance: some at every step, some with few switches at chosen places |
| `clack test -- --schedules all` | Every interleaving that can make a difference |
| `--preemptions N` | With `all`: only those with up to N switches away from a task that could go on |
| `--limit N` | With `all`: stops after N, 100,000 if not said |
| `--seed N` | Another set, and other random numbers |
| `--replay TOKEN` | One interleaving again |

**What `--schedules all` says.** `complete: all that matter were tried` is a statement about this test with its inputs: no interleaving of its steps gives another result. Interleavings that differ only in the order of steps that have nothing to do with each other count as one. `complete up to 2 preemptions` and `not complete: ..` say less, and why.

**What it does not see.** Tasks switch at operations that others can see: locks, atomics, channels, spawn, join, sleep, files. Atomics behave as with `SeqCst`; what a weaker order would allow beyond that is not tried. The clock moves only when every task waits, so a sleep is always long enough for the others; and a `Condvar` wakes nobody who was not notified, which a real one may. Sockets, other programs, HTTP and your own C functions are refused in a simulated test, with the line that called them: put them behind a trait and give the test another one. Without `files`, real files are used, and an exploration that used them is not called complete.

**Loops that look again and again** need `std::hint::spin_loop()` or `yield_now()` in them, so that the others get their turn. Without it the test still ends, but it is not called complete.

A program that is not a test has nothing of this in it, and neither does a test program without such tests.

For a design that you want to check before it is written, `clack add model` has a model checker: it finds the shortest way to a state that must not be, checks that something good always happens in the end, and compares running code with the model.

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
