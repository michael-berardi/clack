// CL4005
struct V { code: &'static str }
fn keep(v: V) { println!("{}", v.code); }
fn f(a: &String) { let v = vec![(a.as_str(), "x")]; for (val, code) in v { keep(V { code: val }); let _ = code; } }
fn main() { f(&"q".to_string()); }
