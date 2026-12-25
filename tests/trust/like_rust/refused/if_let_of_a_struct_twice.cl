// CL4005
struct P { s: String }
fn bs<'a>(o: &'a P, z: &'a P) -> &'a P { let mut r = z; r = if let Some(x) = Some(&o) { x } else { z }; r }
fn bt<'a>(o: &'a P, z: &'a P) -> &'a P { let k = &o; let r: &P = { k }; let q: &P = if r.s.len() > 3 { k } else { z }; q }
fn main() { let d = P { s: "d".to_string() }; let r; { let o = P { s: "o".to_string() }; r = bs(&o, &d); println!("{}", bt(&o, &d).s); } println!("{}", r.s); }
