// CL4004
// The same where the arm is a call
async fn f(v: &mut Vec<i64>) -> usize { v.push(1); v.len() } #[tokio::main] async fn main() { let mut n = vec![1]; let k = &mut n; let (a, b) = tokio::join!(f(k), async { n.len() }); println!("{} {}", a, b); }
