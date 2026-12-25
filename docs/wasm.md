# WebAssembly

Clack builds two kinds of WebAssembly: a module of functions for a browser, Node.js or Deno, and a whole program for a WASI host.

## A module of functions

```
#[no_mangle] pub extern "C" fn greet(name: &str) -> String { format!("Hello, {}!", name) }
```

```
clack build --release --strip --target wasm32-unknown-unknown --emit-loader greet.mjs greet.cl -o greet.wasm
```

```js
import { load } from './greet.mjs';
const m = await load();
m.greet('world');  // "Hello, world!"
```

Numbers, `bool`, `char`, texts (`&str`, `String`) and lists of numbers (`&[f64]`, `Vec<i32>`, `&mut [f32]`) cross the border. 64-bit numbers are BigInts in JavaScript, `usize` and `isize` are numbers. The loader checks every argument, copies texts and lists in and out, gives the memory back, and turns a panic into an `Error` with the message and the line. After a panic the module has stopped, and `load()` makes a new one. The same goes for a function of the host that throws: its error comes out of the call, and what the module was in the middle of is lost.

A function of the host is declared as one of C:

```
extern "C" { #[axiom] fn host_log(text: &str); }
```

called in `unsafe { host_log("hello") }`, and handed over with `load(null, { host_log: (text) => console.log(text) })`. The module imports what the program declares and uses, and nothing else.

Without the loader: the module exports `memory`, `clack_alloc(size)`, `clack_free(address, size)`, `clack_message()` (what a panic said, as a text that ends with a zero), `clack_seed()` (sixteen bytes to fill with random ones before `_initialize()`, for the order of a `HashMap`), and your functions. A text or a list is two numbers, its address and its length; as a result it is one 64-bit number with the length in the upper half.

There is no system under such a module. A function that comes to files, a clock, an environment, a terminal, a network or processes is refused when it is built (CL5012), with the line and what to do instead.

## A program

```
clack run --target wasm32-wasi hello.cl -- some arguments
clack test --target wasm32-wasi
```

Arguments, the environment, the three streams, files and folders, both clocks, sleep, random numbers and the exit status work. `clack run` starts the program with wasmtime or else Node.js; `CLACK_WASM_RUNNER` names another program for that. With them it sees the whole file system; another host decides itself what a program may see. Each test runs in an instance of its own, so one that panics or runs out of stack is one that failed.

## The tools

Clack looks for a clang with wasm32 in `CLACK_WASM_CC`, `CC`, Homebrew's LLVM, the path (`clang`, `clang-30` and so on) and `/usr/lib/llvm-*`, and for `wasm-ld` beside it and in the usual places. `CLACK_WASM_CC` and `CLACK_WASM_LD` name others. Where there is none, the message says how to install them.

## What it does not do

- One thread. Threads, channels and tasks work as long as one can run to its end while the others wait. A program that needs two side by side ends with a message that says so.
- A panic ends the program, in a task too: nothing catches it.
- No network, no processes, and no C code or packages that need a system's headers.
- Modules need a host with SIMD, bulk memory and sign extension: every browser since 2023, Node.js 17 and later.
- `wasm32-wasi` is WASI preview 1. There are no components. It has no rights of files (`set_permissions` gives an error), and the host decides whether `missing/../f` is `f`.
