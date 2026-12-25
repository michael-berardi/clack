// CL4005
fn f(o: &str) -> &str { let r = o.chars().rev().collect::<String>(); let k = &&r; if o.len() > 1 { **k } else { o } }
fn main() { let t = format!("{} text long enough for the heap", 1); println!("{}", f(&t)); }
