# unixsocket

Unix sockets with time limits and the identity of the other end.

```
let fd = unixsocket::connect("/tmp/app.sock", 1000);
```

## Functions

- `listen(path)` (as `std::net::unix_listen`: mode 0600), `accept(listener, timeout_ms)`, `connect(path, timeout_ms)`.
- `read(fd, max, timeout_ms)`, `read_exact(fd, count, timeout_ms)`, `write_all(fd, &bytes, timeout_ms)`, `close(fd)`.
- Errors are `Timeout`, `Closed` or `Broken(text)`. A negative timeout waits.
- `peer_uid(fd)`, `peer_pid(fd)`, `pair()`, `user_id()`, `process_id()`.

## Does not do

- No datagrams, passed descriptors, abstract names or Windows.
- No async: use a thread for each connection.
