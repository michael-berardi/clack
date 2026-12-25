# Six kernels in WebAssembly

The work and the answers are those of the comparison in the Blood compiler's `bench/wasm` (its Blood and its Rust half), so that all three modules get the same bytes and must give the same numbers. `run.mjs` stops at the first wrong answer.

```
clack build --release --strip --target wasm32-unknown-unknown --crate-type cdylib bench/wasm/bench.cl -o clack.wasm
node bench/wasm/run.mjs <blood>/bench/wasm/fixtures clack=clack.wasm blood=blood_bench.wasm rust=rust_bench.wasm
```

The other two modules and the inputs are made as that comparison's README says, without a change: Blood 0.0.22 with its default options, Rust with `opt-level=3`, fat LTO, one unit, `panic=abort` and SIMD.

2026-12-24, Apple silicon, Node.js 22.23.5, processor time of one call, the middle of 25 samples taken in turns. The machine was busy (load 50).

| | Clack | Blood | Rust |
|---|---:|---:|---:|
| module, bytes | 80,686 | 230,360 | 254,008 |
| with gzip, bytes | 29,166 | 73,964 | 95,565 |
| csv_parse | 0.624 ms | 0.547 ms | 0.627 ms |
| csv_count | 0.608 ms | 0.368 ms | 0.583 ms |
| regex_teddy | 7.239 ms | 1.067 ms | 10.279 ms |
| json_ndjson | 17.826 ms | 14.876 ms | 15.735 ms |
| blake3 | 23.999 ms | 2.498 ms | 2.466 ms |
| sha256 | 11.216 ms | 11.220 ms | 10.722 ms |

What the kernels are matters. Blood calls its own libraries for all six, and those for CSV, the search and BLAKE3 use SIMD. Clack has a library for JSON and SHA-256; the other three are plain Clack in `bench.cl`, without SIMD. Its arrays are on the heap, which is a good part of BLAKE3. So the lines for CSV, the search and BLAKE3 compare what one gets from each today, not two compilers on the same code.

A module with one function, `add(a: i32, b: i32) -> i32` with the check for overflow: Clack 2,816 bytes (1,389 with gzip), Blood 2,477 (1,277). Clack's can say after a trap which line it was and why.
