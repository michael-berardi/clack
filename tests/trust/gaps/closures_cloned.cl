fn twice<F: Fn(i64) -> i64 + Clone>(f: F) -> i64 { let g = f.clone(); g(f(1)) }
fn make(n: i64) -> impl Fn(i64) -> i64 + Clone { move |x| x + n }
fn main() { let n = 3; let f = move |x: i64| x + n; let g = f.clone(); println!("{} {}", f(1), g(2)); println!("{}", twice(f)); let m = make(4); println!("{}", twice(m.clone()) + m(0)); let s = "a".to_string(); let h = move || s.len(); let k = h.clone(); println!("{} {}", h(), k()); }
