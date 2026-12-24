// CL4005
fn f<'a>(t: &'a str) -> Option<&'a str> { let k = t.to_uppercase(); let u = k.trim_start_matches(|c: char| c == '-'); (u.len() > 1).then_some(u) }
fn main() { println!("{:?}", f("--abc")); }
