// CL4004
fn f(o: &str) -> &str { let mut s = o.to_string(); let mut c = s.chars(); c.next(); let r = c.as_str(); s.push(char::from(65u8)); let n = r.len(); &o[n..] }
fn main() { let t = format!("{} text long enough for the heap", 1); println!("{}", f(&t)); }
