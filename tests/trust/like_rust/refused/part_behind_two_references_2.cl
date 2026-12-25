// CL4004
fn main() { let mut own = String::from(" xy "); let v = own.trim(); let s = &v; let k = &s[0..1]; own.push('a'); println!("{}", k); }
