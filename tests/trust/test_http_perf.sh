#!/usr/bin/env bash
# HTTP connection pooling, security isolation over pooled handles, and zero-envelope SSE decoding.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
clack="${CLACK:-${1:-$root/build/clack}}"
baseline="${BASELINE_CLACK:-}"
[ "$(uname -s)" = Darwin ] || [ "$(uname -s)" = Linux ] || { echo "skip: needs POSIX"; exit 0; }
echo '#include <curl/curl.h>' | "${CC:-cc}" -E -x c - >/dev/null 2>&1 || { echo "skip: no libcurl headers"; exit 0; }

tmp=$(mktemp -d "${TMPDIR:-/tmp}/clack-http-perf.XXXXXX")
server=""
trap '[ -z "$server" ] || { kill "$server" 2>/dev/null; wait "$server" 2>/dev/null || true; }; rm -rf "$tmp"' EXIT
export CLACK_CACHE_DIR="$tmp/cache"
export ASAN_OPTIONS=detect_leaks=0

# Fast local loopback HTTP/1.1 keep-alive + SSE test server in C (zero interpreter overhead).
cat > "$tmp/srv.c" <<'C'
#define _POSIX_C_SOURCE 200809L
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

static atomic_int g_conns = 0;

static bool write_all(int fd, const char *buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = write(fd, buf + off, len - off);
        if (n <= 0) return false;
        off += (size_t)n;
    }
    return true;
}

static bool send_resp(int fd, int status, const char *reason, const char *extra_hdrs, const char *body, size_t blen, bool close_conn) {
    char hdr[1024];
    int hlen = snprintf(hdr, sizeof hdr,
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: text/plain\r\n"
        "Content-Length: %zu\r\n"
        "Connection: %s\r\n"
        "%s\r\n",
        status, reason, blen, close_conn ? "close" : "keep-alive", extra_hdrs ? extra_hdrs : "");
    return write_all(fd, hdr, (size_t)hlen) && (blen == 0 || write_all(fd, body, blen));
}

static void find_header(const char *req, size_t req_len, const char *name, char *out, size_t out_sz) {
    out[0] = '\0';
    size_t nlen = strlen(name);
    const char *p = req;
    const char *end = req + req_len;
    while (p < end) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        size_t l = nl ? (size_t)(nl - p) : (size_t)(end - p);
        while (l > 0 && (p[l - 1] == '\r' || p[l - 1] == '\n')) l--;
        if (l > nlen && p[nlen] == ':' && strncasecmp(p, name, nlen) == 0) {
            const char *v = p + nlen + 1;
            const char *vend = p + l;
            while (v < vend && (*v == ' ' || *v == '\t')) v++;
            size_t vl = (size_t)(vend - v);
            if (vl >= out_sz) vl = out_sz - 1;
            memcpy(out, v, vl);
            out[vl] = '\0';
            return;
        }
        if (!nl) break;
        p = nl + 1;
    }
}

static void *handle_client(void *arg) {
    int fd = *(int *)arg;
    free(arg);
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);

    char buf[16384];
    size_t used = 0;
    for (;;) {
        char *hdr_end = NULL;
        while (!(hdr_end = strstr(buf, "\r\n\r\n"))) {
            if (used + 1 >= sizeof buf) goto done;
            ssize_t n = read(fd, buf + used, sizeof buf - 1 - used);
            if (n <= 0) goto done;
            used += (size_t)n;
            buf[used] = '\0';
        }
        size_t hdr_len = (size_t)(hdr_end - buf) + 4;
        char cl_str[64];
        find_header(buf, hdr_len, "Content-Length", cl_str, sizeof cl_str);
        size_t cl = cl_str[0] ? (size_t)strtoull(cl_str, NULL, 10) : 0;
        if (hdr_len + cl >= sizeof buf) goto done;
        while (used < hdr_len + cl) {
            ssize_t n = read(fd, buf + used, sizeof buf - 1 - used);
            if (n <= 0) goto done;
            used += (size_t)n;
            buf[used] = '\0';
        }

        char method[16] = {0}, path[256] = {0};
        sscanf(buf, "%15s %255s", method, path);
        char conn_hdr[64];
        find_header(buf, hdr_len, "Connection", conn_hdr, sizeof conn_hdr);
        bool close_conn = strcasecmp(conn_hdr, "close") == 0;

        if (strcmp(path, "/ping") == 0) {
            if (!send_resp(fd, 200, "OK", NULL, "ok", 2, close_conn)) goto done;
        } else if (strcmp(path, "/conn_count") == 0) {
            char b[64];
            int bl = snprintf(b, sizeof b, "%d", atomic_load(&g_conns));
            if (!send_resp(fd, 200, "OK", NULL, b, (size_t)bl, close_conn)) goto done;
        } else if (strcmp(path, "/reset_conn") == 0) {
            atomic_store(&g_conns, 0);
            if (!send_resp(fd, 200, "OK", NULL, "0", 1, close_conn)) goto done;
        } else if (strcmp(path, "/redirect") == 0) {
            if (!send_resp(fd, 302, "Found", "Location: /ping\r\n", "", 0, close_conn)) goto done;
        } else if (strcmp(path, "/echo_headers") == 0) {
            char auth[256], secret[256], cookie[256], ua[256];
            find_header(buf, hdr_len, "Authorization", auth, sizeof auth);
            find_header(buf, hdr_len, "X-Secret", secret, sizeof secret);
            find_header(buf, hdr_len, "Cookie", cookie, sizeof cookie);
            find_header(buf, hdr_len, "User-Agent", ua, sizeof ua);
            char body[1536];
            int bl = snprintf(body, sizeof body,
                "method=%s\nauth=%s\nsecret=%s\ncookie=%s\nua=%s\nbody=%.*s\n",
                method, auth, secret, cookie, ua, (int)cl, buf + hdr_len);
            if (!send_resp(fd, 200, "OK", NULL, body, (size_t)bl, close_conn)) goto done;
        } else if (strcmp(path, "/sse_correct") == 0) {
            const char *hdr =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/event-stream\r\n"
                "Connection: close\r\n\r\n";
            const char *payload =
                "\xef\xbb\xbf""data: hello bom\n\n"
                "event: delta\r\n"
                "data: line1\r\n"
                "data: line2\r\n\r\n"
                "event: empty\r"
                "data:\r\r"
                "data: {\"k\":\"v\\\"q\",\"u\":\"caf\xc3\xa9\"}\n\n"
                ": comment ignored\n"
                "event: orphan_no_data\n\n"
                "data: final\n\n";
            write_all(fd, hdr, strlen(hdr));
            write_all(fd, payload, strlen(payload));
            goto done;
        } else if (strcmp(path, "/sse_bad_utf8") == 0) {
            const char *hdr =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/event-stream\r\n"
                "Connection: close\r\n\r\n";
            const char payload[] =
                "event: ev\xff\xfe\n"
                "data: bad\x80\xffok\xc3\xa9\n\n"
                "data: \xc0\xaf\n\n";
            write_all(fd, hdr, strlen(hdr));
            write_all(fd, payload, sizeof(payload) - 1);
            goto done;
        } else if (strncmp(path, "/sse_bench?n=", 13) == 0) {
            int count = atoi(path + 13);
            if (count <= 0) count = 1000;
            const char *hdr =
                "HTTP/1.1 200 OK\r\n"
                "Content-Type: text/event-stream\r\n"
                "Connection: close\r\n\r\n";
            if (!write_all(fd, hdr, strlen(hdr))) goto done;
            /* Pre-build a 64KB chunk of events for max loopback throughput. */
            const char *ev = "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"text_delta\",\"text\":\"hello world\"}}\n\n";
            size_t ev_len = strlen(ev);
            size_t per_chunk = 65536 / ev_len;
            if (per_chunk < 1) per_chunk = 1;
            char *chunk = malloc(per_chunk * ev_len);
            for (size_t k = 0; k < per_chunk; ++k) memcpy(chunk + k * ev_len, ev, ev_len);
            int left = count;
            while (left > 0) {
                size_t send_n = (size_t)left < per_chunk ? (size_t)left : per_chunk;
                if (!write_all(fd, chunk, send_n * ev_len)) break;
                left -= (int)send_n;
            }
            free(chunk);
            goto done;
        } else {
            if (!send_resp(fd, 404, "Not Found", NULL, "404", 3, close_conn)) goto done;
        }

        if (close_conn) goto done;
        size_t consumed = hdr_len + cl;
        if (used > consumed) memmove(buf, buf + consumed, used - consumed);
        used -= consumed;
        buf[used] = '\0';
    }
done:
    close(fd);
    return NULL;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    addr.sin_port = 0;
    if (bind(srv, (struct sockaddr *)&addr, sizeof addr) != 0) return 1;
    if (listen(srv, 128) != 0) return 1;
    socklen_t len = sizeof addr;
    if (getsockname(srv, (struct sockaddr *)&addr, &len) != 0) return 1;
    printf("%d\n", ntohs(addr.sin_port));
    fflush(stdout);
    for (;;) {
        int c = accept(srv, NULL, NULL);
        if (c < 0) continue;
        atomic_fetch_add(&g_conns, 1);
        int *p = malloc(sizeof *p);
        *p = c;
        pthread_t th;
        if (pthread_create(&th, NULL, handle_client, p) == 0) pthread_detach(th);
        else { close(c); free(p); }
    }
}
C

"${CC:-cc}" -O2 -pthread "$tmp/srv.c" -o "$tmp/srv"
"$tmp/srv" > "$tmp/port" &
server=$!
for _ in $(seq 100); do [ -s "$tmp/port" ] && break; sleep 0.05; done
port=$(cat "$tmp/port")
[ -n "$port" ] || { echo "FAIL: server did not start"; exit 1; }

# 1. Baseline-compatible HTTP keep-alive + SSE envelope benchmark program (compiles on both 0.10.13 and new clack).
cat > "$tmp/bench_base.cl" <<'CL'
use std::http;
use std::time;
use std::env;

fn main() {
    let args = env::args();
    let base = format!("http://127.0.0.1:{}", args[1]);
    let n_http = 500;
    let n_sse = 20000;

    // Warmup + reset connection counter
    let _ = http::get(format!("{}/reset_conn", base));
    let t0 = time::monotonic_ns();
    for _ in 0..n_http {
        let r = http::get(format!("{}/ping", base));
        assert_eq!(r.status, 200);
        assert_eq!(r.body, "ok");
    }
    let http_ns = time::monotonic_ns() - t0;
    let conn_r = http::get(format!("{}/conn_count", base));
    let conns = conn_r.body;

    // Legacy SSE JSON-envelope + json::parse (simulating Gauss decoding event+data)
    let s = http::sse_open("GET", format!("{}/sse_bench?n={}", base, n_sse), "{}", "", 10000);
    let ts0 = time::monotonic_ns();
    let mut got = 0;
    let mut bytes = 0;
    while let Some(env_json) = http::sse_next(s) {
        let j = std::json::parse(&env_json).unwrap();
        let ev = j.get("event").unwrap().as_string();
        let data = j.get("data").unwrap().as_string();
        bytes += ev.len() + data.len();
        got += 1;
    }
    let sse_ns = time::monotonic_ns() - ts0;
    http::sse_close(s);
    assert_eq!(got, n_sse);
    assert!(bytes > 0);
    println!("http_ms={} http_us_per_req={} conns={} sse_env_ms={} sse_env_ns_per_ev={}",
        http_ns / 1000000, http_ns / (n_http * 1000), conns, sse_ns / 1000000, sse_ns / n_sse);
}
CL

# 2. Full new-API correctness + security isolation + concurrency + zero-envelope SSE perf program.
cat > "$tmp/test_new.cl" <<'CL'
use std::http;
use std::time;
use std::env;
use std::thread;

fn assert_field(body: &String, key: &str, expected: &str) {
    let needle = format!("{}={}\n", key, expected);
    assert!(body.contains(&needle), "expected [{}] in [{}]", needle, body);
}

fn main() {
    let args = env::args();
    let port = args[1].clone();
    let base = format!("http://127.0.0.1:{}", port);
    let echo = format!("{}/echo_headers", base);

    // ---- (a) HTTP keep-alive connection reuse & perf ----
    let _ = http::get(format!("{}/reset_conn", base));
    let n_http = 500;
    let t0 = time::monotonic_ns();
    for _ in 0..n_http {
        let r = http::get(format!("{}/ping", base));
        assert_eq!(r.status, 200);
        assert_eq!(r.body, "ok");
    }
    let http_ns = time::monotonic_ns() - t0;
    let conns_str = http::get(format!("{}/conn_count", base)).body;
    // All 500 sequential requests + /conn_count reused the SAME keep-alive connection from /reset_conn -> 0 new accepts!
    assert!(conns_str == "0" || conns_str == "1", "expected pooled keep-alive reuse (<=1 conn), got {}", conns_str);

    // Multi-threaded concurrent pooling test (4 threads x 50 requests = 200 requests)
    let _ = http::get(format!("{}/reset_conn", base));
    let mut handles = Vec::new();
    for _ in 0..4 {
        let u = format!("{}/ping", base);
        let h = thread::spawn(move || {
            for _ in 0..50 {
                let r = http::get(u.clone());
                assert_eq!(r.status, 200);
                assert_eq!(r.body, "ok");
            }
        });
        handles.push(h);
    }
    for h in handles {
        h.join().unwrap();
    }
    let conc_conns = http::get(format!("{}/conn_count", base)).body;
    let conc_n = conc_conns.parse::<i64>().unwrap();
    assert!(conc_n <= 8, "expected concurrent pooling reuse (<=8 conns for 200 reqs), got {}", conc_n);

    // ---- (b) Strict security isolation over pooled handles ----
    let _ = http::get(format!("{}/reset_conn", base));
    // 1. Authorization + custom header + Cookie must NEVER leak to next request on same pooled handle.
    let r1 = http::send("GET", echo.clone(),
        "{\"Authorization\":\"Bearer secret-hdr-tok\",\"X-Secret\":\"classified\",\"Cookie\":\"sid=xyz\"}", "", "{}");
    assert_eq!(r1.status, 200);
    assert_field(&r1.body, "auth", "Bearer secret-hdr-tok");
    assert_field(&r1.body, "secret", "classified");
    assert_field(&r1.body, "cookie", "sid=xyz");

    let r2 = http::send("GET", echo.clone(), "{}", "", "{}");
    assert_eq!(r2.status, 200);
    assert_field(&r2.body, "auth", "");
    assert_field(&r2.body, "secret", "");
    assert_field(&r2.body, "cookie", "");
    let iso_conns = http::get(format!("{}/conn_count", base)).body;
    assert!(iso_conns == "0" || iso_conns == "1", "security test must prove isolation on SAME pooled conn, got {}", iso_conns);

    // 2. options.bearer, options.user_agent, options.redirects must NEVER leak.
    let r3 = http::send("GET", echo.clone(), "{}", "",
        "{\"bearer\":\"secret-opt-bearer\",\"user_agent\":\"leaked-ua/9\",\"redirects\":3}");
    assert_eq!(r3.status, 200);
    assert_field(&r3.body, "auth", "Bearer secret-opt-bearer");
    assert_field(&r3.body, "ua", "leaked-ua/9");

    let r4 = http::send("GET", echo.clone(), "{}", "", "{}");
    assert_eq!(r4.status, 200);
    assert_field(&r4.body, "auth", "");
    assert!(!r4.body.contains("leaked-ua/9"), "User-Agent leaked!");

    let r5 = http::send("GET", format!("{}/redirect", base), "{}", "", "{}");
    assert_eq!(r5.status, 302, "redirects option leaked!");

    // 3. options.basic_user / basic_password must NEVER leak.
    let r6 = http::send("GET", echo.clone(), "{}", "",
        "{\"basic_user\":\"alice\",\"basic_password\":\"s3cr3t\"}");
    assert_eq!(r6.status, 200);
    assert!(r6.body.contains("auth=Basic "));

    let r7 = http::send("GET", echo.clone(), "{}", "", "{}");
    assert_eq!(r7.status, 200);
    assert_field(&r7.body, "auth", "");

    // 4. options.resolve must NEVER leak into CURLSH DNS cache or pooled handles.
    let r8 = http::send("GET", format!("http://pool-leak.invalid:{}/ping", port), "{}", "",
        format!("{{\"no_proxy\":true,\"resolve\":[\"pool-leak.invalid:{}:127.0.0.1\"]}}", port));
    assert_eq!(r8.status, 200);
    let r9 = http::send("GET", format!("http://pool-leak.invalid:{}/ping", port), "{}", "", "{\"no_proxy\":true}");
    assert!(!r9.ok, "resolve DNS override leaked across requests!");

    // 4b. Auth header isolation on stoppable/multi pooled path (thread::spawn uses CURLM pooling).
    let echo_t = echo.clone();
    let base_t = base.clone();
    thread::spawn(move || {
        let _ = http::get(format!("{}/reset_conn", base_t));
        let m1 = http::send("GET", echo_t.clone(),
            "{\"Authorization\":\"Bearer multi-secret\",\"X-Secret\":\"multi-x\"}", "", "{\"bearer\":\"multi-bearer\"}");
        assert_eq!(m1.status, 200);
        let m2 = http::send("GET", echo_t.clone(), "{}", "", "{}");
        assert_eq!(m2.status, 200);
        assert_field(&m2.body, "auth", "");
        assert_field(&m2.body, "secret", "");
        let mc = http::get(format!("{}/conn_count", base_t)).body;
        assert!(mc == "0" || mc == "1", "expected multi pooled conn reuse, got {}", mc);
    }).join().unwrap();

    // 5. POST method + body must NEVER leak into subsequent GET.
    let r10 = http::send("POST", echo.clone(), "{}", "secret-post-body", "{}");
    assert_eq!(r10.status, 200);
    assert_field(&r10.body, "method", "POST");
    assert_field(&r10.body, "body", "secret-post-body");
    let r11 = http::get(echo.clone());
    assert_eq!(r11.status, 200);
    assert_field(&r11.body, "method", "GET");
    assert_field(&r11.body, "body", "");

    // ---- (c) SSE direct zero-envelope correctness + perf ----
    assert!(http::sse_next_event(-1).is_none());
    assert!(http::sse_next_data(-1).is_none());
    assert!(http::sse_next(-1).is_none());

    // Correctness: sse_next_event
    let sc = http::sse_open("GET", format!("{}/sse_correct", base), "{}", "", 5000);
    let mut evs: Vec<(String, String)> = Vec::new();
    while let Some((ev, data)) = http::sse_next_event(sc) {
        evs.push((ev, data));
    }
    assert_eq!(http::sse_status(sc), 200);
    assert!(http::sse_error(sc).is_empty());
    http::sse_close(sc);
    assert_eq!(evs.len(), 5);
    assert_eq!(evs[0].0, "message");
    assert_eq!(evs[0].1, "hello bom");
    assert_eq!(evs[1].0, "delta");
    assert_eq!(evs[1].1, "line1\nline2");
    assert_eq!(evs[2].0, "empty");
    assert_eq!(evs[2].1, "");
    assert_eq!(evs[3].0, "message");
    assert_eq!(evs[3].1, "{\"k\":\"v\\\"q\",\"u\":\"café\"}");
    assert_eq!(evs[4].0, "message");
    assert_eq!(evs[4].1, "final");

    // Correctness: sse_next_data
    let sd = http::sse_open("GET", format!("{}/sse_correct", base), "{}", "", 5000);
    let mut datas: Vec<String> = Vec::new();
    while let Some(d) = http::sse_next_data(sd) {
        datas.push(d);
    }
    http::sse_close(sd);
    assert_eq!(datas.len(), 5);
    assert_eq!(datas[0], "hello bom");
    assert_eq!(datas[1], "line1\nline2");
    assert_eq!(datas[2], "");
    assert_eq!(datas[3], "{\"k\":\"v\\\"q\",\"u\":\"café\"}");
    assert_eq!(datas[4], "final");

    // Correctness: legacy sse_next backwards compatibility
    let sl = http::sse_open("GET", format!("{}/sse_correct", base), "{}", "", 5000);
    let first_env = http::sse_next(sl).unwrap();
    let j0 = std::json::parse(&first_env).unwrap();
    assert_eq!(j0.get("event").unwrap().as_string(), "message");
    assert_eq!(j0.get("data").unwrap().as_string(), "hello bom");
    let second_env = http::sse_next(sl).unwrap();
    let j1 = std::json::parse(&second_env).unwrap();
    assert_eq!(j1.get("event").unwrap().as_string(), "delta");
    assert_eq!(j1.get("data").unwrap().as_string(), "line1\nline2");
    http::sse_close(sl);

    // Malformed UTF-8 in SSE event & data must be sanitized consistently across all 3 SSE APIs.
    let sb1 = http::sse_open("GET", format!("{}/sse_bad_utf8", base), "{}", "", 5000);
    let (bev0, bdat0) = http::sse_next_event(sb1).unwrap();
    let (bev1, bdat1) = http::sse_next_event(sb1).unwrap();
    assert!(http::sse_next_event(sb1).is_none());
    http::sse_close(sb1);
    assert!(std::str::from_utf8(bev0.as_bytes()).is_ok());
    assert!(std::str::from_utf8(bdat0.as_bytes()).is_ok());
    assert!(std::str::from_utf8(bev1.as_bytes()).is_ok());
    assert!(std::str::from_utf8(bdat1.as_bytes()).is_ok());
    assert!(bev0.starts_with("ev"));
    assert!(bdat0.starts_with("bad") && bdat0.ends_with("oké"));
    assert_eq!(bev1, "message");
    assert!(!bdat1.is_empty());

    let sb2 = http::sse_open("GET", format!("{}/sse_bad_utf8", base), "{}", "", 5000);
    let d0 = http::sse_next_data(sb2).unwrap();
    let d1 = http::sse_next_data(sb2).unwrap();
    assert!(http::sse_next_data(sb2).is_none());
    http::sse_close(sb2);
    assert_eq!(d0, bdat0);
    assert_eq!(d1, bdat1);

    let sb3 = http::sse_open("GET", format!("{}/sse_bad_utf8", base), "{}", "", 5000);
    let e0 = http::sse_next(sb3).unwrap();
    let e1 = http::sse_next(sb3).unwrap();
    assert!(http::sse_next(sb3).is_none());
    http::sse_close(sb3);
    let jb0 = std::json::parse(&e0).unwrap();
    let jb1 = std::json::parse(&e1).unwrap();
    assert_eq!(jb0.get("event").unwrap().as_string(), bev0);
    assert_eq!(jb0.get("data").unwrap().as_string(), bdat0);
    assert_eq!(jb1.get("event").unwrap().as_string(), bev1);
    assert_eq!(jb1.get("data").unwrap().as_string(), bdat1);

    // Performance comparison: 20,000 events
    let n_sse = 20000;
    let s1 = http::sse_open("GET", format!("{}/sse_bench?n={}", base, n_sse), "{}", "", 10000);
    let t_env0 = time::monotonic_ns();
    let mut c1 = 0;
    let mut b1 = 0;
    while let Some(env_json) = http::sse_next(s1) {
        let j = std::json::parse(&env_json).unwrap();
        let ev = j.get("event").unwrap().as_string();
        let data = j.get("data").unwrap().as_string();
        b1 += ev.len() + data.len();
        c1 += 1;
    }
    let env_ns = time::monotonic_ns() - t_env0;
    http::sse_close(s1);
    assert_eq!(c1, n_sse);

    let s2 = http::sse_open("GET", format!("{}/sse_bench?n={}", base, n_sse), "{}", "", 10000);
    let t_ev0 = time::monotonic_ns();
    let mut c2 = 0;
    let mut b2 = 0;
    while let Some((ev, data)) = http::sse_next_event(s2) {
        b2 += ev.len() + data.len();
        c2 += 1;
    }
    let ev_ns = time::monotonic_ns() - t_ev0;
    http::sse_close(s2);
    assert_eq!(c2, n_sse);
    assert_eq!(b1, b2);

    let s3 = http::sse_open("GET", format!("{}/sse_bench?n={}", base, n_sse), "{}", "", 10000);
    let t_dat0 = time::monotonic_ns();
    let mut c3 = 0;
    let mut b3 = 0;
    while let Some(data) = http::sse_next_data(s3) {
        b3 += data.len();
        c3 += 1;
    }
    let dat_ns = time::monotonic_ns() - t_dat0;
    http::sse_close(s3);
    assert_eq!(c3, n_sse);
    assert!(b3 > 0);

    // Direct zero-envelope decoding must beat JSON-envelope sse_next + json::parse.
    assert!(ev_ns < env_ns, "expected sse_next_event ({} ns) faster than sse_next+parse ({} ns)", ev_ns, env_ns);

    println!("NEW http_ms={} http_us_per_req={} conns={} conc_conns={} sse_env_ns={} sse_event_ns={} sse_data_ns={}",
        http_ns / 1000000, http_ns / (n_http * 1000), conns_str, conc_n,
        env_ns / n_sse, ev_ns / n_sse, dat_ns / n_sse);
}
CL

run_env() {
    env -u http_proxy -u HTTP_PROXY -u https_proxy -u HTTPS_PROXY -u all_proxy -u ALL_PROXY no_proxy=127.0.0.1,localhost "$@"
}

# Build & run debug and --release with new clack
"$clack" build -o "$tmp/new_dbg" "$tmp/test_new.cl"
"$clack" build --release -o "$tmp/new_rel" "$tmp/test_new.cl"
out_dbg=$(run_env "$tmp/new_dbg" "$port")
out_rel=$(run_env "$tmp/new_rel" "$port")
echo "debug:   $out_dbg"
echo "release: $out_rel"

# ASan check on new API + pooling + security isolation
printf 'int main(void){return 0;}\n' > "$tmp/t.c"
if "${CC:-cc}" -fsanitize=address "$tmp/t.c" -o "$tmp/t" 2>/dev/null && "$tmp/t" 2>/dev/null; then
    asan="$tmp/cc"
    printf '#!/bin/sh\nexec %s "$@" -fsanitize=address -g\n' "${CC:-cc}" > "$asan"
    chmod +x "$asan"
    env CC="$asan" CLACK_LINKER=system CLACK_ROOT_DIR="$root" CLACK_CACHE_DIR="$tmp/cache-asan" \
        "$clack" build -o "$tmp/new_asan" "$tmp/test_new.cl"
    run_env "$tmp/new_asan" "$port" > "$tmp/asan.out" 2> "$tmp/asan.err"
    ! grep -q Sanitizer "$tmp/asan.err" || { echo "FAIL ASan"; cat "$tmp/asan.err"; exit 1; }
    echo "asan:    ok"
fi

# Compare against baseline clack if available
if [ -n "$baseline" ] && [ -x "$baseline" ]; then
    CLACK_CACHE_DIR="$tmp/cache-base" "$baseline" build --release -o "$tmp/base_rel" "$tmp/bench_base.cl"
    out_base=$(run_env "$tmp/base_rel" "$port")
    echo "base013: $out_base"
fi

echo "ok   test_http_perf.sh"
