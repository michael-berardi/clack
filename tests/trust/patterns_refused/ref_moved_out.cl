// CL4005
struct P { name: String, n: i64 }
enum E { A(Option<String>), B }
fn f(v: &Vec<P>) { let mut keep: Vec<&String> = Vec::new(); { let local = vec![String::from("x")]; for s in &local { keep.push(s); } } println!("{:?}", keep); }
fn main() {}
