fn f(stack: &[(usize, String)], path: &[&str]) -> bool { stack.iter().map(|(_, k)| k.as_str()).eq(path.iter().copied()) }
fn g(tags: [String; 2], fields: &[&str]) -> bool { tags.iter().map(String::as_str).ne(fields[1..3].iter().copied()) }
fn main() { println!("{} {} {} {}", f(&[(1, "a".into())], &["a"]), f(&[(1, "a".into())], &["a", "b"]), g(["x".into(), "y".into()], &["0", "x", "y"]), g(["x".into(), "y".into()], &["0", "x", "z"])); }
