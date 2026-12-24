fn two<F: Fn(i64) -> i64>(f: F) -> i64 { f(1) }
fn main() { let s = "a".to_string(); let f = move |x: i64| x + s.len() as i64; let g = f.clone(); println!("{}", two(f) + g(3)); let h = |x: i64| x + 1; let i = h; println!("{}", h(2) + i(3)); }
