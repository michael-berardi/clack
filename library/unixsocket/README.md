# unixsocket

Unix sockets with time limits and the identity of the other end.

```
let fd = unixsocket::connect("/tmp/app.sock", 1000);
```

## Functions

- `listen(path)` (as `std::net::unix_listen`: mode 0600), `accept(listener, timeout_ms)`, `connect(path, timeout_ms)`.
- `read(fd, max, timeout_ms)`, `read_exact(fd, count, timeout_ms)`, `write_all(fd, &bytes, timeout_ms)`, `close(fd)`.
- Errors are `Timeout`, `Closed` or `Broken(text)`; the text has the system's reason. A negative timeout waits.
- After an error in `read_exact` or `write_all` close the socket: part of the message may be gone.
- `peer_uid(fd)`, `peer_pid(fd)`, `pair()`, `user_id()`, `process_id()`.

## Does not do

- No datagrams, passed descriptors, abstract names or Windows.
- Descriptors are non-blocking: do not use them with the `read` and `write` of `std::net`.
- No async: use a thread for each connection.

## Licence

Apache-2.0, as Clack itself.
