// CL4004
fn main() { let mut s = String::from("ab"); s.retain(|c| s.len() > 1 && c == 'a'); println!("{}", s); }
