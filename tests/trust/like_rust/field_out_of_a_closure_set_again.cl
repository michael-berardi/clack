struct P { s: String }
fn same<X>(x: X) -> X { x }
fn b<'a>(o: &'a P, z: &'a String, c: bool) -> &'a String { let mut r = { let f = || &o.s; f() }; if !c { r = z; } r }
fn d<'a>(o: &'a P, z: &'a String, c: bool) -> &'a String { let k = &o.s; let mut r = &*k; if !c { r = z; } let q = &*r; q }
fn main() { let o = P { s: format!("{} long", 1) }; let z = "z".to_string(); println!("{} {} {} {}", same(b(&o, &z, true)), b(&o, &z, false), d(&o, &z, true), d(&o, &z, false)); }
