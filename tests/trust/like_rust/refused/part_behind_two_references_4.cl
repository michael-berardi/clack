// CL4005
fn main() { let k; { let own = String::from("abc"); let v = &own[..]; let s = &v; k = s.trim_matches(|c| c == 'a'); } println!("{}", k); }
