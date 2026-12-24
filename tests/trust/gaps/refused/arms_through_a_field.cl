// CL4004
// A `&mut` to a field, and the same field
struct S { a: Vec<i64>, b: Vec<i64> } #[tokio::main] async fn main() { let mut s = S { a: vec![], b: vec![] }; let x = &mut s.a; let (a, b) = tokio::join!(async { x.push(1); x.len() }, async { s.a.len() }); println!("{} {}", a, b); }
