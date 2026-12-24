// CL4005
fn main() { let a; { let t = format!("{}{}", 12, " a text long enough for the heap"); let r = t.trim_start_matches(|c: char| c.is_ascii_digit()); a = Some(r); } println!("{:?}", a); }
