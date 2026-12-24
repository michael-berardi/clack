# pty

Runs a program on a pseudo-terminal. macOS; the same code is meant for Linux.

```
let mut c = pty::command("/bin/sh");
pty::env(&mut c, "TERM", "xterm-256color");
c.cwd = "/tmp".to_string();
let mut p = pty::spawn(&c, 24, 80).unwrap();
pty::write_str(&p, "exit\n").unwrap();
```

## Functions

- `command(program)`, `arg`, `env`, `env_remove`; fields `clear_env`, `cwd`. The environment is inherited. An empty `cwd` keeps this program's folder.
- `spawn(&c, rows, cols) -> Result<Pty, String>`: the program leads its own session and process group. `Pty` has `fd` and `pid`.
- `read(&p, max, timeout_ms)`: `Data(bytes)`, `Timeout` or `Closed`. A negative timeout waits.
- `write(&p, &bytes)` waits while the program does not read. `write_timeout(&p, &bytes, timeout_ms)` gives the number of bytes taken in time.
- `write_str(&p, text)`, `resize(&p, rows, cols)`, `size(&p)`.
- `try_wait(&mut p)`, `wait(&mut p)`: `Exit { code, signal }`; a signal gives code 128 + signal.
- `signal(&p, sig)` and `kill(&p)`: the whole group, until the program has been waited for; after that its number may be another program's. `signal_program(&p, sig)`: the program only. `foreground(&p)`: group in front.
- `terminate(&mut p, grace_ms)`: SIGTERM, then SIGKILL to what is left of the group, then reap. `close(&mut p)`.

## Does not do

- No Windows.
- `fd` is non-blocking: use `read` and `write` of this package.
- On macOS a program with unread output does not finish exiting: read until `Closed` before `wait`.

## Licence

Apache-2.0, as Clack itself.
