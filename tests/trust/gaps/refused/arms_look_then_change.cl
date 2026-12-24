// CL4004
// The first arm looks through a `&`, the second changes it
#[tokio::main] async fn main() { let mut n = vec![1]; let r = &n; let (a, b) = tokio::join!(async { r.len() }, async { n.push(2); 1 }); println!("{} {}", a, b); }
