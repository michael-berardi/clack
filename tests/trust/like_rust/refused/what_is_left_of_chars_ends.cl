// CL4005
fn f(o: &str) -> &str { let s = format!("{}x", o); let mut c = s.chars(); c.next(); let k = c.as_str(); let q = &k; *q }
fn main() { let t = format!("{} text long enough for the heap", 1); println!("{}", f(&t)); }
