// CL4004
fn main() { let r: &Option<String>; let mut o = Some(format!("x{}", 1)); let p = &o; let s = match &p { Some(s) => s.as_str(), None => "z" }; o = None; println!("{}", s); }
