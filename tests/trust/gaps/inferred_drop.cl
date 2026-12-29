fn check_runtime_scalars() {
    let r = std::http::get("http://127.0.0.1:1/");
    let st = r.status;
    let ok = r.ok;
    std::mem::drop(st);
    core::mem::drop(ok);
    let out = std::process::run("/bin/true", Vec::new());
    let code = out.code;
    let ook = out.ok;
    std::mem::drop(code);
    core::mem::drop(ook);
    assert!(st >= 0 || !ok || code >= 0 || !ook);
}
fn main() {
    let mut v = std::env::args();
    let n = v.len();
    let saved = v.clone();
    let borrowed = &v;
    drop(borrowed);
    assert_eq!(borrowed.len(), n);
    assert!(!v.is_empty());
    drop(v);
    assert_eq!(saved.len(), n);
    v = std::env::args();
    assert_eq!(v.len(), n);
    std::mem::drop(v);
    drop(n);
    assert!(n > 0);
    let x = std::math::sqrt(4.0);
    drop(x);
    assert_eq!(x, 2.0);
    println!("done");
}
