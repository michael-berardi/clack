// CL4004
// rustc: error[E0505]
fn main() { let mut v = vec![String::from("a"), "b".into()]; let s = &mut v[1..]; drop(v); s[0].push('c'); println!("{}", s[0]); }
