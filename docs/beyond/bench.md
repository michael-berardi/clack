# Benchmarks against Blood

For the parent to merge: changelog lines, guide text, and what the first measurement says.

## Changelog

- `bench/suite` has a Blood version of all 22 programs, and `run_suite.py` a `blood` lane (`blood build`) and a `blood-o3` lane (`--opt 3 --lto thin`). For every language it now reports CPU time beside wall time, instructions and cycles (macOS), the size of the program and, with `--build-reps N`, the time to build with an empty cache and after a one-line change. The checks each language keeps on are printed and stored with the results.
- `bench/suite/run_tooling.py` is new: check, test and first build of Clack and Blood on generated projects of 1,000, 10,000 and 100,000 lines.

## Guide

    python3 bench/suite/run_suite.py --clack build/clack --blood PATH/blood --reps 11 --build-reps 3
    python3 bench/suite/run_tooling.py --clack build/clack --blood PATH/blood --reps 5

Results go to `bench/suite/build/results.json` and `bench/suite/build/tooling/results.json`. Without `--blood` the suite runs without that lane.

## How it is kept fair

- Same algorithm, same output; a program that prints anything else is reported and not timed.
- Both compilers are used as they come. Overflow and bounds checks are on in both, and both leave out those they prove impossible.
- The Blood programs were tuned with measured variants until none was faster. Where its library has a faster function for the job, that one is used: `sort_i64` (55 ms, `sort` 950), `sort_unstable` for text (35, 160), `json.Doc` (23, `json.Value` 63), `count_byte`, `split_views`, `update_or_insert`.
- Not used, since it changes the work: swapping the rows in `levenshtein` in place of copying them, moving the bodies of `nbody` inside the first loop, hand-written SIMD.
- Clack's `sort_str` is stable and Blood's `sort_unstable` is not.
- C fuses multiplications and additions by itself (Apple clang's default). Rust, Clack and Blood do not.

## First numbers (preliminary)

Apple M5 Max, Clack 0.6.2 at 454fdf9, Blood 0.0.22, 24 December 2026, machine busy (load 35 to 68). CPU time, median of 11 in turns. To be measured again on a quiet machine before any of it is published.

Clack is first in 7 of 22, level (within 3%) in 4, behind in 11. Against the faster of the two Blood lanes alone: ahead in 8, level in 4, behind in 10.

| Behind in | Clack | Best other | Ratio |
|---|---|---|---|
| map_str | 53.5 ms | Blood 17.0 | 3.16 |
| map_int | 463 | Blood 194 | 2.39 |
| json | 43.6 | Blood 22.8 | 1.91 |
| file_lines | 58.0 | Blood 36.3 | 1.60 |
| nbody | 172 | C 116 (Blood 160) | 1.48 |
| str_build | 86.9 | Blood 59.0 | 1.47 |
| str_split | 71.0 | Blood 49.1 | 1.44 |
| sort_str_hand | 108 | Blood 85.0 | 1.27 |
| mandelbrot | 198 | C 178 (Blood 199) | 1.11 |
| levenshtein | 135 | Blood 129 | 1.05 |
| sort_int_hand | 257 | Blood 249 | 1.03 |

By cycles, levenshtein (1.01) and sort_int_hand (1.02) are level.

### Why, and what to do

Shares are of samples (`sample`, larger inputs, a program with symbols). "Tried" was measured with a changed copy of the runtime or program outside this repository.

- **map_str:** SipHash 47%, `free` and `malloc` 28%, searching 12%. Every key is a `malloc`, every entry another one, and get then insert hashes twice. Blood keeps text of up to 23 bytes inside the 24-byte value, hashes with a cheap multiply, and compares 16 tags at once. Its default map hash has no secret seed (`std.SecureMap` has one), Clack's has: keep a seed in whatever replaces SipHash. Tried: a seeded multiply hash, 18 to 22% less CPU. Next: take over the buffer of a moved key in `clack_map_set_raw` (now copied, then freed), and put short text inline.
- **map_int:** `clack_map_set_raw` and `map_index` 40% (cache misses: index, entry, then the key elsewhere), allocation about 28%, `clack_str_push_i64` 13%, SipHash 7%. The hash alone gave 4 to 7%. Next: inline short keys, or keys in blocks owned by the map. A `format!` text that never leaves a loop body can reuse one buffer.
- **json:** `json_value` 28%, `json_write` 21%, `json_quote` 20%, `json_string` 15%. A node for every value and pointers between them (118 MiB against 44). Blood parses into one flat array and guesses the shape of an object from the one before. Next: a flat array of nodes, and remembering while parsing that a text needs no escapes, so writing copies it.
- **file_lines:** writing the file is 42% and the same in both. `memchr` 23%, `clack_str_lines_packed` 12%, `memmove` 9%: the text is searched twice and copied whole (170 MiB against 51), though the text outlives the list. Next: use `clack_str_lines_parts` there (str_split already gets it), and make `for l in text.lines()` build no list; written that way it is not faster today.
- **str_split:** `memchr` 18% for words of 5 bytes, `clack_str_push_i64` 11%, `memcmp` 9% for a separator of one byte, growing the list about 15%. Tried: no `memcmp` for one byte and room for 16 parts at once, 4 to 17% less. Next: find separators 16 or 32 bytes at a time.
- **str_build:** 97% in `main`. Without the counting it takes 49 ms and not 69, level with Blood: the count of bytes is kept in 64-bit lanes. Next: count in byte lanes and add them up every 255 rounds, as for `iter().filter(..).count()`, which is slower still (111 ms).
- **sort_str_hand:** 89% in `msort`, waiting for memory: fewer instructions than Blood (665 against 788 million) and more cycles (458 against 397). Each comparison follows a pointer to the text. Inline short text fixes this too.
- **nbody, mandelbrot:** fused multiply-add in C. C with `-ffp-contract=off` is as slow as Clack or slower, and Clack with it on is as fast as C (nbody 115 against 111 ms). It changes the last digits, so it should be asked for, as with `mul_add`, not become the default. Blood's 7% in nbody is not explained; keeping the outer body in locals did not help Clack.
- **levenshtein, sort_int_hand:** level within the noise; nothing to fix before a quiet run says otherwise.

`*m.entry(k).or_insert(0) += 1` is slower than get and insert (81 against 65 ms): it searches up to three times and copies the key. One runtime call that returns the place of the value would do.

### Tools

CPU time, median of 3 in turns.

| | Clack 1k | Blood 1k | Clack 10k | Blood 10k | Clack 100k | Blood 100k |
|---|---|---|---|---|---|---|
| check from nothing | 17 ms | 242 | 108 | 526 | 2,788 | 3,114 |
| check unchanged | 17 | 7 | 109 | 6 | 2,738 | 8 |
| check, one body changed | 16 | 20 | 107 | 21 | 2,717 | 24 |
| check, signature changed | 17 | 34 | 101 | 35 | 2,389 | 44 |
| test from nothing | 101 | 2,447 | 985 | 2,903 | 15,040 | 9,192 |
| test unchanged | 38 | 5 | 295 | 6 | 2,989 | 7 |
| test, one test reached | 97 | 153 | 967 | 176 | 14,575 | 527 |

First release build of hello: Clack 27 ms, 33,776 bytes; Blood 722 ms, 135,856 bytes. Installed: 3.3 MiB (and a C compiler) against 222.5 MiB. Peak memory at 100,000 lines: check 483 MiB against 585.

In the suite, a build after a one-line change takes 51 ms of CPU in Clack (median over the programs), 92 in C, 277 in Blood.

- **`clack check` is not linear.** 100 modules take 2.8 billion instructions, 1,000 take 71 billion. In the profile of 1,000 modules, 45% is `unique_among` in `sema.c`: it compares every name with every other. `one_name_each`, `type_seen` and `like_library` also search lists by `strcmp`. A hash of names, as `clack_named` already is, makes them linear. This matters before any caching: it is what a first check costs.
- **`clack test` at 100,000 lines:** clang takes 9 of 15 s, in about 25 files of C, all of them again after any edit. Compiling only the files whose C changed and running only the tests that reach the change is what brings Blood to 0.5 s.
