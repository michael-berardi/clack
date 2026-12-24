fn main() { let mut v = vec![1, 2, 3]; let r = std::panic::catch_unwind(move || { let s = &mut v[2..5]; s[0] = 1; }); println!("{}", r.is_err()); }
