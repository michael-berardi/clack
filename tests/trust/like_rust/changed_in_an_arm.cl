// What one arm of join! changes is changed outside of it.
#[tokio::main]
async fn main() { let mut n = 0; { let mut inc = |k: i64| { n += k; n }; let (a, b) = tokio::join!(async { inc(1) }, async { 2 }); println!("{} {}", a, b); } println!("{}", n); let mut m = 5; let (a, _) = tokio::join!(async { m += 1; m }, async { 2 }); println!("{} {}", a, m); }
