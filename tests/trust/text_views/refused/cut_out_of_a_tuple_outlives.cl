// CL4005
fn main() { let r: &str; { let s = String::from("ab:down"); let (_a, _b) = s.split_once(":").unwrap(); let pair = (s.trim(), 4); let (w, _) = pair; r = match w { "z" => "zed", v => &v[1..] }; } println!("{}", r); }
