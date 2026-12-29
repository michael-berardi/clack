// std::http on Windows, which is made of WinHTTP: events as they come, closing a stream that says nothing, downloads to names that are not ASCII.
use std::http;
use std::{env, fs, time};
fn main() {
    let args = env::args();
    let base = format!("http://127.0.0.1:{}", args[1]);
    let start = time::monotonic_ns();
    let s = http::sse_open("GET", format!("{}/events", base), "{}", "", 0);
    for _ in 0..3 { println!("{}", http::sse_next(s).unwrap()); }
    println!("status {}", http::sse_status(s));
    assert!(http::sse_headers(s).contains("text/event-stream"));
    http::sse_close(s);
    println!("closed at once: {}", (time::monotonic_ns() - start) / 1000000 < 5000);

    let r = http::get(format!("{}/short", base));
    println!("short: {} {} {} [{}]", r.status, r.ok, r.error_kind, r.error);
    let r = http::send("GET", format!("{}/big", base), "{}", "", "{\"save_to\":\"größe 1.bin\"}");
    println!("saved: {} {}", r.ok, fs::metadata("größe 1.bin").unwrap().len());
    let r = http::send("GET", format!("{}/empty", base), "{}", "", "{\"save_to\":\"größe 1.bin\"}");
    println!("in its place: {} {}", r.ok, fs::metadata("größe 1.bin").unwrap().len());
    let r = http::get(format!("{}/a/../b/./../echo?x=ü#part", base));
    println!("{}", std::json::parse(&r.body).unwrap().get("path").unwrap().as_string());
    let r = http::get(format!("http://me:p%40w@127.0.0.1:{}/echo", args[1]));
    println!("{}", std::json::parse(&r.body).unwrap().get("auth").unwrap().as_string());
    let r = http::send("GET", format!("{}/echo", base), "{\"X-Extra\":\"ü\"}", "", "{}");
    println!("{} [{}]", r.ok, r.error);
    let r = http::get("http://no-such-host.invalid/");
    println!("{} {}", r.error_kind, r.error);
    let big = "0123456789".repeat(100000);
    let r = http::post_json(format!("{}/echo", base), "{}", format!("\"{}\"", big));
    println!("sent: {}", std::json::parse(&r.body).unwrap().get("body").unwrap().as_string().len());
}
