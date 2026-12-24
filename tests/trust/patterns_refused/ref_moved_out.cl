// CL4005
struct P { name: String, n: i64 }
fn f() { let mut keep: Vec<&P> = Vec::new(); { let local = vec![P { name: String::from("x"), n: 1 }]; for s in &local { keep.push(s); } } println!("{} {}", keep[0].name, keep[0].n); }
fn main() {}
