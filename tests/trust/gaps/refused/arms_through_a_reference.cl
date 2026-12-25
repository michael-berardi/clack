// CL4004
// One arm changes a list through a `&mut`, the other looks at it
#[tokio::main] async fn main() { let mut n = vec![1]; let k = &mut n; let (a, b) = tokio::join!(async { k.push(1); 1 }, async { n.len() }); println!("{} {}", a, b); }
