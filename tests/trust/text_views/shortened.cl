fn f(s: &str) -> usize { let mut rest = s; let mut n = 0; while let Some((w, r)) = rest.split_once(' ') { n += w.len(); rest = r; } n }
fn main() { println!("{}", f("a b c")); let s = String::from(" xy "); let mut t = s.as_str(); t = t.trim(); t = &t[1..]; println!("{t}"); let mut u = "ab c"; u = u.split_once(' ').unwrap().1; println!("{u}"); }
