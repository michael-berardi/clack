#[derive(Debug)] struct N { v: Vec<String> }
fn tail<'a>(n: &'a N) -> &'a [String] { if let [_, r @ ..] = n.v.as_slice() { r } else { &[] } }
fn opt<'a>(o: Option<&'a [u8]>) -> &'a [u8] { match o { Some([b'a', r @ ..]) => r, Some(x) => x, None => b"" } }
fn args(a: &[&str]) -> String { match a { ["get", r @ ..] => format!("get {}", r.join(",")), [f, .., l] => format!("{}{}", f, l), r => format!("{:?}", r) } }
fn sum(v: &[i32]) -> i32 { if let [f, r @ ..] = v { f + sum(r) } else { 0 } }
fn mid(v: &[(i32, String)]) -> usize { match v { [_, m @ .., _] if m.len() > 1 => m.iter().map(|x| x.1.len()).sum(), [m @ .., _] => m.len(), _ => 9 } }
fn main() { let n = N { v: vec!["a".into(), "b".into(), "c".into()] }; println!("{:?} {:?}", tail(&n), opt(Some(b"abc"))); println!("{} {} {}", args(&["get", "x", "y"]), args(&["q", "r"]), args(&["z"]));
 println!("{} {} {}", sum(&[1, 2, 3]), mid(&[(1, "a".into()), (2, "bb".into()), (3, "ccc".into()), (4, "d".into())]), mid(&[]));
 let arr = [1, 2, 3]; let [a, rest @ ..] = arr; println!("{} {:?}", a, rest); let [x, y @ ..] = &arr; println!("{} {:?}", x, y.len());
 let f = |v: &[i32]| match v { [_, r @ ..] => r.len(), _ => 0 }; println!("{}", f(&arr)); let mut out: Vec<&[i32]> = vec![]; let mut c = &arr[..]; while let [_, r @ ..] = c { out.push(r); c = r; } println!("{:?}", out); }
