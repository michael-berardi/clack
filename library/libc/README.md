# libc

The C library's calls, constants and structs for programs that need them, named as in Rust's `libc` crate, for macOS and Linux on arm64 and x86_64.

```sh
clack add libc
```

```rust
fn main() {
    let mut st = libc::stat::zeroed();
    unsafe {
        if libc::stat("/etc/hosts", &mut st) != 0 {
            println!("error {}", libc::errno());
            return;
        }
    }
    println!("{} bytes", st.st_size);
}
```

Every call needs `unsafe`.

Where it differs from Rust:

- `*p`, `*p = x` and `(*p).field` work on an address that C gave, for numbers and structs of them, and `(*p).name.as_ptr()` with `CStr::from_ptr(..)` for a text. A reference into such a place is not given out: copy the value.
- The address of a value of the program is only handed to C, right in the call: `buffer.as_mut_ptr().cast()`, `&mut st`, `stat.as_mut_ptr()` of a `MaybeUninit`. It cannot be kept in a variable.
- `std::mem::zeroed()` and `MaybeUninit` give zeros, for numbers, raw pointers, and structs and arrays of them.
- Where C takes a text or a buffer, `&str` or `&mut Vec<u8>` of the length you say does as well.
- `errno()` and `set_errno(..)` read and set `errno`. Read it right after the call that failed.
- `signal` takes the name of a function: `libc::signal(libc::SIGTERM, on_term)`. As in C, a handler must not allocate memory or print; Clack does not check this.
- `statfs` has the fields that programs use, not all of C's. The `ri_uuid` of `rusage_info_v2` is the two numbers `ri_uuid0` and `ri_uuid1`.
