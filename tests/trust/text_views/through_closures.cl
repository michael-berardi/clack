fn ext(path: &str) -> &str { let file = Some(path).unwrap_or(path); file }
fn e5(path: &str) -> &str { let file = path.split_once('/').map(|t| t.0).unwrap_or(""); file }
fn e6(path: &str) -> &str { let file = path.strip_prefix('/').map(|t| t).unwrap_or(""); file }
fn e7(path: &str) -> &str { let f = path.strip_prefix('/'); let file = match f { Some(t) => Some(t), None => None }.unwrap_or(""); file }
fn main() { println!("{}{}{}{}", ext("/a/b.tar.gz"), e5("/a"), e6("/a"), e7("/a")); }
