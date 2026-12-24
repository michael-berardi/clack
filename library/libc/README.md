# libc

The C library's calls, constants and structs for programs that need them, named as in Rust's `libc` crate, for macOS and Linux on arm64.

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

- A C pointer that is only handed around, such as a `DIR *` or the `pw_dir` of a `passwd`, is its address, a `usize`. `strlen` and `memcpy` read what is there.
- Where C takes a text or a buffer, pass `&str` or `&mut Vec<u8>` of the length you say.
- `open` and `openat` always take a mode, and `fcntl` an argument.
- `errno()` and `set_errno(..)` read and set `errno`. Read it right after the call that failed.
- `signal` takes the name of a function: `libc::signal(libc::SIGTERM, on_term)`. As in C, a handler must not allocate memory or print; Clack does not check this.
- `statfs` and `sockaddr_un` have the fields that programs use, not those of C. The `ri_uuid` of `rusage_info_v2` is the two numbers `ri_uuid0` and `ri_uuid1`.
