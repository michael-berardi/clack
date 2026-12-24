fn main() { let d = "x".to_string(); let o = format!("abcdefg{}", 1); let r = { let mut t = &d; for x in [&o].iter() { t = *x; } t }; println!("{}", r); }
