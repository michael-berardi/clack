struct S<'a> { r: &'a str }
fn b<'a>(o: &'a Option<String>, z: &'a str) -> &'a str { let mut r = z; if o.is_some() { r = S { r: o.as_deref().unwrap() }.r; } r }
fn main() { println!("{}", b(&Some("x".to_string()), "z")); }
