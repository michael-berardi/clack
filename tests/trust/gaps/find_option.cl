fn key(s: &str) -> Option<&str> { let i = s.find('=')?; Some("k") }
fn pos(s: &str) -> usize { let a = s.find("a"); let b = s.rfind("a"); if a == b { return 1; } if a.is_none() { 0 } else { a.unwrap() + b.unwrap() } }
struct S; impl S { fn find(&self, n: i64) -> Option<String> { if n > 0 { Some(n.to_string()) } else { None } } }
fn main() {
    println!("{:?} {} {}", key("a=b"), pos("banana"), pos("xx"));
    let x = S.find(3); if let Some(t) = x { println!("{}", t); }
    let t = "hello world"; let at = t.find(' '); let end = match at { Some(i) => i, None => t.len() }; println!("{}", &t[..end]);
    if t.find("wor") == Some(6) && t.find("zzz") == None { println!("yes"); }
    let (a, b) = (t.find("h"), t.find("d")); println!("{:?} {:?}", a, b);
}
