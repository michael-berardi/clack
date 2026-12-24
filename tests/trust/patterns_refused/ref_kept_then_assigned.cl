// CL4004
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f() { let mut o = Some(String::from("a")); let mut held: Vec<&String> = Vec::new(); match &o { Some(s) => held.push(s), None => {} } o = None; println!("{:?}", held); }
fn main() {}
