fn w<T>(x: T) -> Option<T> { Some(x) }
fn s<T>(x: T) -> T { x }
fn p(x: &str) -> (&str, i64) { (x, 1) }
fn a(t: &str) -> Option<&str> { let r = t.trim_start_matches(|c: char| c.is_ascii_digit()); w(r) }
fn b(t: &str) -> &str { let r = t.trim_end_matches(|c: char| c == 'p'); s(r) }
fn c(t: &str) -> &str { let r = t.trim_matches(|c: char| c.is_ascii_digit()); p(r).0 }
fn main() { let t = format!("{}{}", 12, " a text long enough for the heap"); println!("{:?} {:?} {:?}", a(&t), b(&t), c(&t)); }
