use std::time::{Duration, Instant};
struct B { started: Instant }
fn main() { let mut e = B { started: Instant::now() }; e.started -= Duration::from_millis(5); println!("{}", e.started.elapsed() >= Duration::from_millis(5)); e.started += Duration::from_secs(100); println!("{}", e.started > Instant::now());
  let mut s = std::time::SystemTime::UNIX_EPOCH; s += Duration::from_secs(3); s -= Duration::from_secs(1); println!("{:?}", s.duration_since(std::time::UNIX_EPOCH).unwrap()); }
