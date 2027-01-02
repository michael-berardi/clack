fn main() { let mut n = 0; while let Some(s) = std::io::read_line() { n += 1; println!("{} {}", s.len(), std::crypto::sha256::str(&s)); } println!("{}", n); }
