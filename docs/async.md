# async, tasks and HTTP

Code written with `async` and `.await` builds, without an event loop. An `async fn` is a function, an `async` block is a block, and `.await` waits where it stands. What has to run beside the caller gets a thread of its own.

```rust
use std::http;
use std::time;

async fn status(url: String) -> i64 {
    http::send("GET", url, "{}", "", "{\"timeout_ms\":5000}").await.status
}

async fn main() {
    let page = task::spawn(status(String::from("https://example.com/")));
    match task::timeout(2000, page).await {
        Ok(done) => println!("{}", done.unwrap()),
        Err(why) => println!("{}", why),
    }
    select! {
        _ = time::sleep_ms(100) => println!("tick"),
    }
}
```

## What there is

| tokio | Clack |
|---|---|
| `tokio::spawn(work(x))`, `spawn(async move { .. })` | `task::spawn(..)`, gives a `JoinHandle<T>` |
| `spawn_blocking(move \|\| ..)` | `task::spawn_blocking(..)` |
| `handle.await`, `handle.abort()`, `handle.is_finished()` | the same; `.await` gives `Result<T, String>`; also `task::join(handle)` |
| `tokio::time::timeout(d, op)` | `task::timeout(milliseconds, op)`, gives `Result<T, String>` |
| `tokio::time::sleep(d)`, `interval` | `std::time::sleep_ms(milliseconds)`, in a loop for an interval |
| `join!(a, b)` | `join!(a, b)`, gives a tuple |
| `select! { x = a => .., }` | the same, with `biased;`, without guards and `else` |
| `mpsc`, `oneshot` | `std::sync::channel_new`, `channel_send`, `channel_recv` |
| `tokio::process`, `tokio::net`, `tokio::fs` | `std::process`, `std::net`, `std::fs` |

`task::spawn`, `spawn_blocking` and `timeout` need no `use`; write `use std::task;` for `task::join`.

## Waiting points

A task is stopped, by `abort` or because time is up, only where it waits: at `.await`, and in `sleep_ms`, `channel_recv`, `net::read`, `write`, `tcp_accept`, `tcp_connect`, `process::run`, `run_timeout`, `pipe_read_line`, `pipe_wait`, `http` requests, and waiting for another task. It leaves there: nothing after that point runs, and what it holds is released. A request that is stopped is dropped, and a program started with `process::run` or `run_timeout` is ended.

## Where it differs from tokio

- A future is not a value that waits to be run. `let a = fetch();` runs `fetch` there and then, and `a.await` only gives what it returned. To run two at the same time, use `join!` or `task::spawn`. `task::timeout`, `spawn`, `join!` and `select!` do delay what is written inside them.
- Every task is a thread. 2000 waiting tasks use about 40 MB and no CPU. There is no limit of worker threads, and no work is moved between them.
- What a task uses of the function around it becomes its own, as with `async move`; `join!` and `select!` arms get copies, so a change there is not seen outside. A task cannot change a `&mut` of the caller.
- `?` and `return` cannot stand in an `async` block that runs where it is written, nor inside `task::timeout`. Put it into an `async fn`.
- What a task returns has to be known. Where it is not, write `let h: JoinHandle<T> = ..`.
- `task::timeout` cannot interrupt computing, a `mutex_lock`, `process::shell`, `io::read_line`, `fs` or the lookup of a host name. It reports `Err` only if a wait was cut short.
- `select!`: the first arm that takes something (a message, a connection, data) or finishes wins, and the others are stopped before its branch runs. A losing arm takes nothing from a channel or a socket. The pattern has to match every value.
- A panic in a task ends the program. When `main` returns, tasks end with it.
- Channels carry `String`, have no size limit, and every receiver of one channel takes from the same queue. There is no `Notify`, `broadcast`, `watch` or `Semaphore`.
- Tasks need macOS or Linux.

## HTTP

`http::send(method, url, headers_json, body, options_json)` gives an `HttpResponse` with `status`, `ok`, `headers`, `body`, `error` and `error_kind`. `ok` means a response arrived, also for 404. Certificates and host names are always checked, and TLS is 1.2 or newer.

| option | meaning |
|---|---|
| `timeout_ms` (30000; 0 for none), `connect_timeout_ms` | time limits |
| `bearer`, `basic_user`, `basic_password` | authorization; not sent on to another host |
| `query`, `form` | objects of texts, numbers and booleans, encoded for you |
| `user_agent`, `no_proxy`, `resolve` | `resolve` takes `["host:port:address"]` |
| `redirects` | how many to follow; 0 by default, unlike reqwest |
| `https_only` | refuse `http`, also after a redirect |
| `max_bytes` | refuse a longer response |
| `save_to` | write a 2xx body to this file (readable by you only); it appears only when complete |

A JSON body is text with a `Content-Type` header, or use `http::post_json`. An unknown option is an error.

`error_kind` is empty, `status` (400 or higher), `timeout` (also while connecting), `connect`, `tls`, `redirect`, `protocol`, `too_large`, `cancelled`, `invalid` or `other`.

Not there: multipart uploads, reading a response body piece by piece (use `save_to`, or `sse_open` for event streams), cookies, and a client that keeps connections open between requests.
