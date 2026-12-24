// CL4004
struct P { name: String, n: i64 }
fn f() { let mut o = Some(P { name: String::from("a"), n: 1 }); let mut held: Vec<&P> = Vec::new(); match &o { Some(s) => held.push(s), None => {} } o = None; println!("{} {}", held[0].name, held[0].n); }
fn main() {}
