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
| `std::thread::spawn(move \|\| ..)`, `handle.join()` | the same, with a closure or an `fn() -> T`; it is a task like the others, so a panic is an `Err` for who waits, and it has `abort` and `.await` |
| `handle.await`, `handle.abort()`, `handle.is_finished()` | the same; `.await` gives `Result<T, String>`; also `task::join(handle)` |
| `tokio::time::timeout(d, op)` | `task::timeout(d, op)` with a `Duration` or a number of milliseconds, gives `Result<T, String>` |
| `tokio::time::sleep(d)`, `sleep_until`, `interval`, `interval_at` with `set_missed_tick_behavior` and `reset` | the same names in `std::task`; also `std::time::sleep_ms(milliseconds)` |
| `sync::Mutex`, `RwLock` | `std::task::Mutex`, `RwLock`: `lock().await` gives the guard, and can be stopped; `const_new` for a `static` |
| `block_on(op)` | `std::task::block_on(op)` |
| `join!(a, b)` | `join!(a, b)`, gives a tuple |
| `select! { x = a => .., }` | the same, with `biased;`, without guards and `else` |
| `sync::mpsc::channel::<T>(n)`, `unbounded_channel` | `std::task::mpsc`, the same names |
| `sync::oneshot`, `broadcast`, `watch` | `std::task::oneshot`, `broadcast`, `watch` |
| `sync::Semaphore` | `std::task::Semaphore`, also `static GATE: Semaphore = Semaphore::const_new(4);` |
| `tokio::process`, `tokio::net`, `tokio::fs` | `std::process`, `std::net`, `std::fs`; `Command::output()`, `status()` and `Child::wait()` stop when the time is up, and with `kill_on_drop(true)` the program ends then |

The names on the left can stay as they are: `use tokio::sync::{mpsc, Mutex};` finds what is on the right, and so does `tauri::async_runtime::spawn`.

`task::spawn`, `spawn_blocking` and `timeout` need no `use`; write `use std::task;` for `task::join`.

`?` and `return` in an `async` block go to the end of that block, as in Rust. Where the block does not say its whole type, write it: `let r: Result<i64, String> = async { .. }.await;`.

## Channels and semaphores

```rust
use std::task::{mpsc, oneshot};

enum Job { Double(i64, oneshot::Sender<i64>) }

async fn work(mut jobs: mpsc::Receiver<Job>) {
    while let Some(job) = jobs.recv().await {
        match job { Job::Double(n, back) => { let _ = back.send(n * 2); } }
    }
}

async fn main() {
    let (tx, rx) = mpsc::channel(16);
    task::spawn(work(rx));
    let (back, answer) = oneshot::channel();
    tx.send(Job::Double(21, back)).await.unwrap();
    println!("{:?}", answer.await);
}
```

| type | methods |
|---|---|
| `mpsc::Sender<T>`, `UnboundedSender<T>` | `send` (waits while the channel is full), `try_send`, `is_closed`, `closed`, `clone` |
| `mpsc::Receiver<T>`, `UnboundedReceiver<T>` | `recv` gives `Option<T>`, `try_recv`, `close`, `len`, `is_empty` |
| `oneshot::Sender<T>`, `Receiver<T>` | `send` gives the value back in `Err` if no one listens; `rx.await`, `try_recv`, `close` |
| `broadcast::Sender<T>`, `Receiver<T>` | `send`, `subscribe`, `receiver_count`; `recv`, `try_recv`, `resubscribe` |
| `watch::Sender<T>`, `Receiver<T>` | `send`, `borrow`, `subscribe`; `changed`, `has_changed`, `borrow`, `borrow_and_update` |
| `Semaphore` | `acquire`, `acquire_many`, `try_acquire`, `add_permits`, `available_permits`, `close`; the permit goes back when it is dropped, or with `drop(permit)` |

Errors are texts, the ones tokio shows: `channel closed`, `no available capacity`, `channel empty`, `channel lagged by 3`, `semaphore closed`. `borrow` gives a copy of the value, so `*rx.borrow()` and `rx.borrow().clone()` are the same. A `Semaphore` is shared with `clone`, without an `Arc`.

What a channel carries is told by the first thing that is sent, also from inside a task. Where nothing tells, write `mpsc::channel::<T>(n)`. A channel cannot carry a reference, or a struct with one in it.

## Waiting points

A task is stopped, by `abort` or because time is up, only where it waits: at `.await`, and in `sleep_ms`, `channel_recv`, `channel_recv_timeout`, `send`, `recv`, `acquire` and `changed` of the channels above, `net::read`, `write`, `tcp_accept`, `tcp_connect`, `process::run`, `run_timeout`, `pipe_read_line`, `pipe_wait`, `http` requests, and waiting for another task. It leaves there: nothing after that point runs, and what it holds is released. A `std::sync` mutex it still held is unlocked, also after a panic, and is not poisoned. A request that is stopped is dropped, and a program started with `process::run` or `run_timeout` is ended.

## Where it differs from tokio

- Nothing is polled by hand: `Future::poll`, `poll_fn`, `Poll` and `Context` are refused with `CL3005`. `.await`, `join!`, `select!` and `timeout` do what they are mostly used for.
- What an `async fn` or an `async` block gives runs where it is waited for, as in Rust: `let a = fetch();` does nothing until `a.await`, and one that is dropped never runs. It can be given to a function (`F: Future<Output = T>`), returned (`impl Future`), and kept (`Pin<Box<dyn Future<Output = T>>>`). It then runs to its end in one go, in the thread that waits: `poll`, `Context` and `Waker` are not there. To run two at the same time, use `join!` or `task::spawn`. A program that uses what an `async fn` gives as a plain value, without `.await`, gets the value: there the call runs at once.
- Every task is a thread. 2000 waiting tasks use about 40 MB and no CPU. There is no limit of worker threads, and no work is moved between them.
- What a task uses of the function around it becomes its own, as with `async move`; What one arm of `join!` or `select!` changes is changed outside, too; a variable that one arm changes and another one uses is refused, as in Rust (`CL4004`). Changing something of the caller through a `&mut` in a task is refused (`CL4004`), also in a closure that the task calls. Reading through one gives the task a copy.
- A task can call the closures around it. What such a closure took with `move` goes to the task, and what it only looks at is copied. `std::thread::spawn` is stricter, as in Rust: a closure that borrows something is refused there (`CL4005`), unless it is there as long as the program runs: a reference to a `static`, or whatever a `T: 'static` or a `&'static T` parameter was given.
- Generic functions and types can be `async`, spawn tasks and have channels and handles of their own types: `async fn all<T>(xs: Vec<T>) -> Vec<T>`, `struct Hub<T> { tx: mpsc::Sender<T> }`. A `Box<dyn Fn(..)>` or `Box<dyn Trait>` can go into a task or a channel. With a reference for `T` this is refused, because it could be gone before the task is.
- A `#[linear]` value can go into a task and come out of one. `join!` and `select!` arms cannot take one, because they work with copies. Where a task can be stopped (in `task::timeout`, in an arm of `select!`, and in any task if the program uses `abort`), it cannot be held at an `.await`, because nothing after that point may run. Use it before, or keep it outside.
- `?` and `return` cannot stand in an operation given to `task::timeout`, `spawn`, `join!` or `select!`, except in an `async` block there.
- What a task returns has to be known. Where it is not, write `let h: JoinHandle<T> = ..`.
- `task::timeout` cannot interrupt computing, a `mutex_lock`, `process::shell`, `io::read_line`, `fs` or the lookup of a host name. It reports `Err` only if a wait was cut short.
- `select!`: the first arm that takes something (a message, a connection, data) or finishes wins, and the others are stopped before its branch runs. A losing arm takes nothing from a channel or a socket. The pattern has to match every value.
- A panic in a task is an `Err` for who waits for it (`task panicked: ..`), and the program goes on. What the task held is dropped, the newest first, as in Rust: the `drop` of your types runs, files and sockets are closed, and locks, permits and ends of channels are released. Memory of plain texts and lists that were in use at that moment is not given back. After a second panic, in one of those drops, the rest of them does not run. In `join!` and `select!` the panic goes on in the caller. A panic in `main`, in a thread of the older `thread::spawn(function, number)` or for lack of memory ends the program.
- When `main` returns, tasks end with it.
- A task or an arm cannot use a struct that holds a reference.
- There is no `Notify`. A `JoinSet` is there; for one that is told to go on, use an `mpsc` or `oneshot` channel.
- The older channels of `std::sync` (`channel_new`) carry `String`, and all receivers take from one queue.
- Tasks need macOS or Linux.

## HTTP

`http::send(method, url, headers_json, body, options_json)` gives an `HttpResponse` with `status`, `ok`, `headers`, `body`, `error` and `error_kind`. `ok` means a response arrived, also for 404. Certificates and host names are always checked, and TLS is 1.2 or newer. Line breaks in a header, an address, `bearer` or `user_agent` are refused.

| option | meaning |
|---|---|
| `timeout_ms` (30000; 0 for none), `connect_timeout_ms` | time limits |
| `bearer`, `basic_user`, `basic_password` | authorization; not sent on to another host |
| `query`, `form` | objects of texts, numbers and booleans, encoded for you |
| `user_agent`, `no_proxy`, `resolve` | `resolve` takes `["host:port:address"]` |
| `redirects` | how many to follow; 0 by default, unlike reqwest. `Authorization` and `Cookie` are not sent on to another host; other headers of yours, such as `X-Api-Key`, are, as in reqwest |
| `https_only` | refuse `http`, also after a redirect |
| `max_bytes` | refuse a longer response |
| `save_to` | write a 2xx body to this file (readable by you only); it appears only when complete |

A JSON body is text with a `Content-Type` header, or use `http::post_json`. An unknown option is an error.

`error_kind` is empty, `status` (400 or higher), `timeout` (also while connecting), `connect`, `tls`, `redirect`, `protocol`, `too_large`, `cancelled`, `invalid` or `other`.

For an event stream, `http::sse_headers(stream)` returns the response headers as JSON with lowercase keys, as in `response.headers`. Read it before `http::sse_close`, including when `sse_next` returns `None` without an event (for example, a 429 with `Retry-After`). It returns `"{}"` before headers arrive, for a closed or invalid stream, or if the header block or its JSON exceeds 64 KiB.

Not there: compressed responses (none are asked for, and one that comes anyway is given as it is), multipart uploads, reading a response body piece by piece (use `save_to`, or `sse_open` for event streams), cookies, and a client that keeps connections open between requests.
