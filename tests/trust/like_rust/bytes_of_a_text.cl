fn pick<'a>(a: &'a str, b: &'a [u8]) -> &'a [u8] { if a.len() > b.len() { a.as_bytes() } else { b } }
fn opt(a: &str) -> Option<&[u8]> { if a.is_empty() { None } else { Some(a.as_bytes()) } }
fn m(a: &str) -> &[u8] { match a { "x" => b"lit", _ => a.as_bytes() } }
fn main() { println!("{:?} {:?} {:?} {:?}", pick("abc", &[1]), opt("q"), opt(""), m("yy")); }
