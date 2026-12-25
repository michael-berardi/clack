use std::fmt;
struct N(String); impl fmt::Display for N { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { f.pad(&self.0) } }
struct M(f64); impl fmt::Display for M { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { if let Some(p) = f.precision() { write!(f, "M {:.1$}", self.0, p) } else { write!(f, "M {} {:?}", self.0, f.width()) } } }
fn main() { let n = N("ab".to_string()); println!("[{:>5}] [{:<4}] [{:^6}] [{:*^6}] [{}]", n, n, n, n, n); println!("{:.2} {} {:7}", M(1.234), M(2.5), M(1.0)); }
