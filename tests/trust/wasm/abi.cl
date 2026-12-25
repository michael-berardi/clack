use std::collections::HashMap;
extern "C" {
    #[axiom] fn host_log(text: &str);
    #[axiom] fn host_add(a: i32, b: i64, c: f64, d: bool, e: char, f: usize) -> f64;
    #[axiom] fn host_name(n: u32) -> String;
    #[axiom] fn host_bytes(b: &[u8]) -> Vec<u16>;
    #[axiom] fn host_fill(b: &mut [f64]);
    #[axiom] fn host_yes(b: bool) -> bool;
    #[axiom] fn host_unused(b: bool) -> bool;
    #[axiom] #[link_name("host_c")] fn as_c(text: &str, b: &[u8], n: usize) -> i32;
    #[axiom] fn host_at(p: *const u8, n: usize) -> u64;
}
#[no_mangle] pub extern "C" fn numbers(a: i8, b: u8, c: i16, d: u16, e: i32, f: u32) -> i64 { a as i64 + b as i64 + c as i64 + d as i64 + e as i64 + f as i64 }
#[no_mangle] pub extern "C" fn small(a: i8) -> i8 { a.wrapping_add(1) }
#[no_mangle] pub extern "C" fn big(a: u64, b: i64) -> u64 { a ^ (b as u64) }
#[no_mangle] pub extern "C" fn sizes(a: usize, b: isize) -> isize { a as isize + b }
#[no_mangle] pub extern "C" fn floats(a: f32, b: f64) -> f64 { a as f64 * b }
#[no_mangle] pub extern "C" fn single(a: f32) -> f32 { a.sqrt() }
#[no_mangle] pub extern "C" fn next(c: char, up: bool) -> char { if up { ((c as u8) + 1) as char } else { c } }
#[no_mangle] pub extern "C" fn not(b: bool) -> bool { !b }
#[no_mangle] pub extern "C" fn greet(name: &str) -> String { format!("Hello, {}! {}", name, name.len()) }
#[no_mangle] pub extern "C" fn fixed() -> &'static str { "always the same" }
#[no_mangle] pub extern "C" fn same(s: String) -> String { s }
#[no_mangle] pub extern "C" fn doubled(v: &[f64]) -> Vec<f64> { v.iter().map(|x| x * 2.0).collect() }
#[no_mangle] pub extern "C" fn sorted(v: Vec<i32>) -> Vec<i32> { let mut v = v; v.sort(); v }
#[no_mangle] pub extern "C" fn scale(v: &mut [f32], by: f32) { let mut i = 0; while i < v.len() { v[i] = v[i] * by; i += 1; } }
#[no_mangle] pub extern "C" fn total(v: &Vec<u64>) -> u64 { let mut n = 0u64; for x in v { n += *x; } n }
#[no_mangle] pub extern "C" fn words(s: &str) -> String {
    let mut m: HashMap<String, i64> = HashMap::new();
    for w in s.split_whitespace() { *m.entry(w.to_string()).or_insert(0) += 1; }
    let mut all: Vec<String> = m.iter().map(|(k, v)| format!("{}={}", k, v)).collect();
    all.sort();
    all.join(",")
}
#[no_mangle] pub extern "C" fn divide(a: i32, b: i32) -> i32 { a / b }
#[no_mangle] pub extern "C" fn picks(v: &[u8], i: usize) -> u8 { v[i] }
#[no_mangle] pub extern "C" fn refuses(s: &str) { panic!("no {} here", s); }
#[no_mangle] pub extern "C" fn deep(n: i64) -> i64 { if n == 0 { 0 } else { 1 + deep(n - 1) } }
#[no_mangle] pub extern "C" fn mathy(x: f64) -> String { format!("{} {} {} {:.3}", x.sin(), x.powf(2.5), x.ln(), x.exp()) }
#[no_mangle] pub extern "C" fn calls() -> String {
    let data = vec![1u8, 2u8, 255u8];
    unsafe {
        host_log("from inside: ü");
        let sum = host_add(-1, 1i64 << 40, 0.5, true, 'z', 7);
        let name = host_name(3);
        let bytes = host_bytes(&data);
        let mut f = vec![1.0, 2.0];
        host_fill(&mut f);
        let c = as_c("till nul", &data, 3);
        let at = host_at(data.as_ptr(), 3);
        format!("{} {} {:?} {:?} {} {} {}", sum, name, bytes, f, host_yes(false), c, at)
    }
}
#[no_mangle] pub extern "C" fn threads() -> i64 {
    let (tx, rx) = std::sync::mpsc::channel();
    let t = std::thread::spawn(move || { let mut n = 0i64; for x in rx { n += x; } n });
    for i in 0..10 { tx.send(i as i64).unwrap(); }
    drop(tx);
    t.join().unwrap()
}
/* `room` and `put` are names that the loader has itself, and `d0` is one it once gave its own copies. */
#[no_mangle] pub extern "C" fn named(room: &str, put: &[f64], d0: i32, own: i32) -> f64 { room.len() as f64 + put.iter().sum::<f64>() + d0 as f64 + own as f64 }
/* The host may call back in there while it has the list, and the memory may grow. */
#[no_mangle] pub extern "C" fn filled() -> f64 { let mut f = vec![1.0, 2.0]; unsafe { host_fill(&mut f); } f[1] }
#[no_mangle] pub extern "C" fn more_memory(n: i32) -> i32 { let v = vec![1u8; n as usize]; v.len() as i32 }
