struct P { s: String }
fn a<'a>(o: &'a P, z: &'a P, c: i32) -> &'a P { let mut r = z; if c > 0 { r = match c { 1 => { let k = &o; k } 2 => { &o } _ => { { let k = &&o; k } } }; } r }
fn b<'a>(o: &'a String, c: bool) -> &'a String { let k = &o; let r: &String = if c { { k } } else { unsafe { k } }; r }
fn main() { let p = P { s: "p".to_string() }; let q = P { s: "q".to_string() }; println!("{} {} {} {}", a(&p, &q, 0).s, a(&p, &q, 1).s, a(&p, &q, 2).s, a(&p, &q, 3).s); println!("{} {}", b(&p.s, true), b(&p.s, false)); }
