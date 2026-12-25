// CL4005
fn f(o: &str) -> &str { let r = o.to_string(); let k = &r; *k }
fn main() { let t = format!("{} text long enough for the heap", 1); println!("{}", f(&t)); }
