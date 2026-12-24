// CL4005
fn main() { let r: &str; { let s = String::from("ab:down"); let w = s.trim(); r = match w { "z" => "zed", v => &v[1..] }; } println!("{}", r); }
