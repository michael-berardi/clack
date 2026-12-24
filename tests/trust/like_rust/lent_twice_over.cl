macro_rules! params { ($($p:expr),+ $(,)?) => { vec![$(To::to_sql(&$p)),+] }; }
trait To { fn to_sql(&self) -> String; } impl To for i64 { fn to_sql(&self) -> String { format!("i{}", self) } } impl To for str { fn to_sql(&self) -> String { format!("s{}", self) } } impl To for String { fn to_sql(&self) -> String { format!("S{}", self) } } impl<T: To + ?Sized> To for &T { fn to_sql(&self) -> String { (**self).to_sql() } }
struct R { path: String, at: i64 }
fn each(rows: &[R]) -> Vec<Vec<String>> { let mut a = Vec::new(); for R { path, at } in rows { a.push(params![path, at]); } for r in rows { a.push(params![&r.path, r.at, r.path.as_str(), &&r.at]); } let m: Vec<(String, i64)> = vec![("q".into(), 5)]; for (p, n) in &m { a.push(params![p, n]); } m.iter().for_each(|(p, n)| a.push(params![p, n])); let o = Some(3i64); if let Some(x) = &o { a.push(params![x, *x]); } a }
fn main() { println!("{:?}", each(&[R { path: "p".into(), at: 1 }])); }
