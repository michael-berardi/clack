// CL4005
fn a<'a>(l: &'a str) -> &'a str { let own = l.to_string(); let s = &&own; s.trim() }
fn b(l: &str) -> &str { let own = l.to_string(); let s = &own; let t = &s; t.trim_matches(|c| c == 'a') }
fn main() { println!("{}{}", a("x"), b("y")); }
