// CL4004
fn main() { let o = format!("abcdefghijklmnopqrstuvwxyz{}", 1); let k: Option<&str> = None; let r = k.unwrap_or(o.as_str()); drop(o); println!("{}", r); }
