struct S<'a> { r: &'a str }
enum E { A(String, Vec<i64>), B }
fn a<'a>(o: &'a Option<String>, z: &'a str) -> &'a str { match &o { Some(s) => s, None => z } }
fn e<'a>(o: &'a E, z: &'a str) -> &'a str { let r = if let E::A(s, _) = &o { s.as_str() } else { z }; r }
fn v<'a>(o: &'a E) -> Option<&'a Vec<i64>> { match &o { E::A(_, v) => Some(v), E::B => None } }
fn m(o: &Option<Vec<i64>>) -> &i64 { let q = o; let x = q.as_ref().map(|v| &v[0]).unwrap(); x }
fn main() { let x = Some("x".to_string()); let e1 = E::A("e".to_string(), vec![5]); println!("{} {} {:?} {} {:?}", a(&x, "z"), e(&e1, "z"), v(&e1), m(&Some(vec![7])), v(&E::B)); println!("{}", S { r: a(&None, "n") }.r); }
