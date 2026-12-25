# Tests of concurrent code, and models

For the parent to merge: changelog lines first, then a page for the guide (`docs/simulated.md`), then notes.

## Changelog

- **Simulated tests.** `#[test(simulated)]` and `#[tokio::test(start_paused = true)]` run all threads and tasks of a test under a scheduler of Clack's own, one at a time, with a clock of its own: an hour of sleeps ends at once, and every run is the same. A deadlock fails at once and says what each task waits for.
- `clack test -- --schedules N` tries N interleavings, makes the first that fails as short as it gets, prints it step by step with source lines, and gives a `--replay` token that repeats it. `--schedules all` tries every interleaving that matters and says whether that was complete.
- `#[test(simulated, files)]` keeps files in memory, and `faults` lets calls for files fail on purpose.
- `tokio::time::advance`.
- **New package `model`:** model checking with shortest counterexamples, liveness under fairness, symmetry, code beside a model, and linearizability.
- `rotate_left` and `rotate_right` of numbers are a few steps instead of a loop over the bits, and work for `i8`.
- The clone of an array is an array of the same length, also where its type is not written.
- `trait Real<M: Model>`: the bound is asked of `M`, not of the type that implements `Real`.

## Guide: tests of threads and tasks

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

**What it does not see.** Tasks switch at operations that others can see: locks, atomics, channels, spawn, join, sleep, files. Atomics behave as with `SeqCst`; what a weaker order would allow beyond that is not tried. Sockets, other programs, HTTP and your own C functions are refused in a simulated test, with the line that called them: put them behind a trait and give the test another one. Without `files`, real files are used, and an exploration that used them is not called complete.

**Loops that look again and again** need `std::hint::spin_loop()` or `yield_now()` in them, so that the others get their turn. Without it the test still ends, but it is not called complete.

A program that is not a test has nothing of this in it, and neither does a test program without such tests.

## Notes for the parent

- `runtime/clack_sim.c` and `compiler/sim_glue.h` are new. Hooks: `codegen_c.c` (`g->sim`, the test runner), `cas.c`, `embed.c`, `driver.c`, `build.sh` (one more runtime part, linked only where it is used; which libraries a part needs is asked by name now, not by place), `clack_rt.c` (the message for `--schedules` without such tests), `clack_thread.c` (`clack_no_real_time`), `clack_std.cl` (`task__advance`).
- It replaces the functions of the C library by name (`pthread_mutex_lock`, `clock_gettime`, `open`, ..) in the test program only. Windows: a simulated test says that it needs macOS or Linux.
- The reduced search was checked against one that leaves nothing out (`CLACK_SIM_NAIVE=1`): the same set of results for all nine small programs in `tests/trust/simulated/small.cl` at 0, 1 and 2 preemptions, and without a bound wherever the full search ended.
- Gaps of the compiler that were met and not fixed: `std::ops::Range<usize>` as a written type (`fn r(&self) -> std::ops::Range<usize>`: expected std::ops::Range, found Range), and a field of the type `()` behind a reference (`struct Call<T> { op: T }`, `&call.op` of a `Call<()>`: expected &(), found &i64). `count_ones`, `leading_zeros` and their like in `clack_methods.cl` loop over the bits where the compiler does not see through it.
