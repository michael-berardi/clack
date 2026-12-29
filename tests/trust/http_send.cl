// std::http::send against the local server of test_http_send.sh. What this prints is http_send.txt.
use std::http;
use std::fs;
use std::time;
use std::env;

fn get(url: &String, options: String) -> HttpResponse {
    http::send("GET", url.clone(), "{}", "", options)
}
fn member(body: &String, name: String) -> String {
    std::json::parse(body).unwrap().get(name).unwrap().as_string()
}
async fn fetch(url: String) -> String {
    let r = http::send("GET", url, "{}", "", "{}").await;
    r.error_kind
}
fn ms_since(start: i64) -> i64 { (time::monotonic_ns() - start) / 1000000 }

async fn main() {
    let args = env::args();
    let base = format!("http://127.0.0.1:{}", args[1]);
    let secure = format!("https://127.0.0.1:{}/echo", args[2]);
    let dir = args[3].clone();
    let echo = format!("{}/echo", base);

    let r = http::send("POST", echo.clone(), "{\"Content-Type\":\"application/json\",\"X-Extra\":\"1\"}", "{\"a\":1}",
        "{\"bearer\":\"tok\",\"user_agent\":\"tester/1\",\"query\":{\"q\":\"a b&c\",\"n\":2}}");
    println!("{} {} {}", r.status, r.ok, r.error_kind.is_empty());
    println!("{}", member(&r.body, "path"));
    println!("{} {} {} {}", member(&r.body, "method"), member(&r.body, "auth"), member(&r.body, "agent"), member(&r.body, "extra"));
    println!("{} {}", member(&r.body, "type"), member(&r.body, "body"));
    println!("header: {}", r.headers.contains("\"x-reply\":\"yes\""));

    let r = get(&echo, "{\"basic_user\":\"me\",\"basic_password\":\"pw\"}".to_string());
    println!("basic: {}", member(&r.body, "auth"));
    let r = http::send("POST", echo.clone(), "{}", "", "{\"form\":{\"k\":\"v w\",\"on\":true}}");
    println!("form: {} {}", member(&r.body, "type"), member(&r.body, "body"));
    let r = http::send("DELETE", echo.clone(), "{}", "", "{}");
    println!("delete: {}", member(&r.body, "method"));

    // The retry delay is only in the headers. The returned JSON outlives the stream.
    let s = http::sse_open("GET", format!("{}/rate-limit", base), "{}", "", 5000);
    assert!(http::sse_next(s).is_none());
    assert_eq!(http::sse_status(s), 429);
    assert!(http::sse_error(s).is_empty());
    let headers = std::http::sse_headers(s);
    http::sse_close(s);
    assert!(std::json::parse(&headers).is_ok());
    assert_eq!(member(&headers, "x-label"), "caf?");
    assert_eq!(member(&headers, "retry-after"), "90");
    assert_eq!(http::sse_headers(s), "{}");
    assert_eq!(http::sse_headers(-1), "{}");
    let r = get(&format!("{}/rate-limit", base), "{}".to_string());
    assert_eq!(r.status, 429);
    assert!(std::json::parse(&r.headers).is_ok());
    assert_eq!(member(&r.headers, "retry-after"), "90");
    assert_eq!(member(&r.headers, "x-label"), "caf?");

    let r = get(&format!("{}/missing", base), "{}".to_string());
    println!("status: {} {} {} {}", r.status, r.ok, r.error_kind, r.body);
    let start = time::monotonic_ns();
    let r = get(&format!("{}/slow", base), "{\"timeout_ms\":200}".to_string());
    println!("slow: {} {} {}", r.ok, r.error_kind, ms_since(start) < 2000);
    let r = get(&"http://127.0.0.1:1/".to_string(), "{\"connect_timeout_ms\":60000}".to_string());
    println!("refused: {} {}", r.ok, r.error_kind);

    let r = get(&format!("{}/hop", base), "{}".to_string());
    println!("no redirects: {}", r.status);
    let r = get(&format!("{}/hop", base), "{\"redirects\":3,\"bearer\":\"tok\"}".to_string());
    println!("followed: {} {}", r.status, member(&r.body, "auth"));
    let r = get(&format!("{}/away", base), "{\"redirects\":3,\"bearer\":\"tok\"}".to_string());
    println!("other host: {} [{}]", r.status, member(&r.body, "auth"));
    let r = http::send("GET", format!("{}/away", base), "{\"Authorization\":\"Bearer own\",\"Cookie\":\"s=1\"}", "", "{\"redirects\":3}");
    println!("other host, own headers: {} [{}] [{}]", r.status, member(&r.body, "auth"), member(&r.body, "cookie"));
    let r = http::send("GET", format!("{}/hop", base), "{\"Authorization\":\"Bearer own\"}", "", "{\"redirects\":3}");
    println!("same host, own headers: {} [{}]", r.status, member(&r.body, "auth"));
    let r = get(&format!("{}/file", base), "{\"redirects\":3}".to_string());
    println!("redirect to a file: {} {}", r.ok, r.error_kind);
    for bad in vec!["{\"X-A\":\"1\\r\\nX-Extra: 2\"}".to_string(), "{\"X-A: 1\\nX-Extra\":\"2\"}".to_string(), "{\"X-A\":\"1\\u0000\"}".to_string(), "{\"\":\"1\"}".to_string()] {
        let r = http::send("GET", echo.clone(), bad, "", "{}");
        println!("header refused: {} {}", r.ok, r.error_kind);
    }
    let r = get(&echo, "{\"bearer\":\"tok\\r\\nX-Extra: 2\"}".to_string());
    println!("bearer refused: {} {}", r.ok, r.error_kind);
    let r = get(&echo, "{\"user_agent\":\"a\\r\\nX-Extra: 2\"}".to_string());
    println!("user agent: [{}]", if r.ok { member(&r.body, "extra") } else { r.error_kind.clone() });
    let r = get(&format!("{}\r\nX-Extra: 2", echo), "{}".to_string());
    println!("address: [{}]", if r.ok { member(&r.body, "extra") } else { r.error_kind.clone() });
    let r = http::send("GET\r\nX-Extra: 2", echo.clone(), "{}", "", "{}");
    println!("method refused: {} {}", r.ok, r.error_kind);
    let r = get(&format!("{}/loop", base), "{\"redirects\":2}".to_string());
    println!("loop: {} {}", r.ok, r.error_kind);

    let r = get(&echo, "{\"https_only\":true}".to_string());
    println!("https only: {} {}", r.ok, r.error_kind);
    let r = get(&secure, "{}".to_string());
    println!("self-signed: {} {} {}", r.ok, r.status, r.error_kind);

    let r = get(&format!("{}/big", base), "{\"max_bytes\":1000}".to_string());
    println!("too large: {} {}", r.ok, r.error_kind);
    let file = format!("{}/got", dir);
    let options = format!("{{\"save_to\":\"{}\",\"max_bytes\":1000}}", file);
    let r = get(&format!("{}/big", base), options);
    println!("too large to save: {} {}", r.error_kind, fs::exists(&file));
    let options = format!("{{\"save_to\":\"{}\"}}", file);
    let r = get(&format!("{}/missing", base), options.clone());
    println!("not found is not saved: {} {}", r.status, fs::exists(&file));
    let r = get(&format!("{}/big", base), options.clone());
    println!("saved: {} {} {}", r.ok, fs::file_size(&file), r.body.len());
    let r = get(&format!("{}/empty", base), options);
    println!("saved empty: {} {}", r.ok, fs::file_size(&file));
    let r = get(&format!("{}/big", base), format!("{{\"save_to\":\"{}/no/such\"}}", dir));
    println!("cannot save: {} {}", r.ok, r.error_kind);

    let r = get(&echo, "{\"no_proxy\":true}".to_string());
    println!("no proxy: {}", r.status);
    let r = get(&format!("http://name.invalid:{}/echo", args[1]),
        format!("{{\"no_proxy\":true,\"resolve\":[\"name.invalid:{}:127.0.0.1\"]}}", args[1]));
    println!("resolve: {}", r.status);
    let r = get(&echo, "{\"verify\":false}".to_string());
    println!("unknown option: {} {}", r.ok, r.error_kind);

    let start = time::monotonic_ns();
    let r = task::timeout(200, fetch(format!("{}/slow", base))).await;
    println!("under timeout: {} {}", r.is_err(), ms_since(start) < 2000);
    let h = task::spawn(fetch(format!("{}/slow", base)));
    time::sleep_ms(100).await;
    let start = time::monotonic_ns();
    h.abort();
    println!("aborted: {} {}", h.await.is_err(), ms_since(start) < 500);
    let start = time::monotonic_ns();
    select! {
        kind = fetch(format!("{}/slow", base)) => println!("unexpected {}", kind),
        _ = time::sleep_ms(100) => println!("select: timer"),
    }
    println!("request dropped: {}", ms_since(start) < 2000);
    let (a, b) = join!(fetch(format!("{}/missing", base)), fetch(echo.clone()));
    println!("join: {} [{}]", a, b);

    let r = get(&format!("{}#frag?ignored=1", echo), "{\"query\":{\"a\":\"1\"}}".to_string());
    println!("fragment query: {} {}", member(&r.body, "path"), r.headers.contains("\"set-cookie\":\"a=1, b=2\""));
    let r = http::request("POST", echo.clone(), "{}", "raw-plain", 5000);
    println!("raw post: [{}] {} {}", member(&r.body, "type"), member(&r.body, "length"), member(&r.body, "body"));
    let r = http::send("PUT", echo.clone(), "{}", "", "{}");
    println!("empty put: {} [{}] {}", member(&r.body, "method"), member(&r.body, "type"), member(&r.body, "length"));
    let r = http::send("PUT", format!("{}/see", base), "{}", "payload", "{\"redirects\":3}");
    println!("put 303: {} {}", r.status, member(&r.body, "method"));
    let r = http::send("DELETE", format!("{}/see", base), "{}", "", "{\"redirects\":3}");
    println!("delete 303: {} {}", r.status, member(&r.body, "method"));
}
