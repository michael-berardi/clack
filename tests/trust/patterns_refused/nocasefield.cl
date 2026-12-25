// CL3007
enum K { A { path: String, n: i32 }, B }
fn main() { let k = K::A { path: "a".to_string(), n: 3 }; match &k { K::A { path, n, more } => println!("{path} {n}"), K::B => {} } }
