// A part of a text that a closure cut is a part, no copy: what a function makes of it may be given back.
fn id<'a>(s: &'a str) -> Option<&'a str> { if s.len() > 3 { Some(s) } else { None } } fn rest01<'a>(t: &'a str) -> Option<&'a str> { let r = t.trim_start_matches(|c: char| c.is_ascii_digit()); id(r) }
fn id2(s: &str) -> &str { &s[1..] } fn rest02(t: &str) -> &str { let r = t.trim_start_matches(|c: char| c.is_ascii_digit()); id2(r) }
fn rest04(t: &str) -> Option<&str> { let r = t.split_once(|c: char| c == (44u8 as char)).unwrap().1; (r.len() > 3).then_some(r) }
fn rest05(t: &str) -> Option<&str> { let r = t.trim_end_matches(|c: char| c.is_alphabetic()); r.strip_prefix("12") }
fn rest07(t: &str) -> Option<(&str, &str)> { let r = t.trim_end_matches(|c: char| c.is_alphabetic()); r.split_once(",") }
struct P<'a> { a: &'a str } fn mk<'a>(a: &'a str) -> P<'a> { P { a } } fn rest08(t: &str) -> String { let p = { let r = t.trim_end_matches(|c: char| c.is_alphabetic()); mk(r) }; p.a.to_string() }
fn rest09(t: &str) -> Option<&str> { let r = t.trim_start_matches(|c: char| c.is_ascii_digit()); let o: Option<&str> = (r.len() > 3).then_some(r); o.filter(|x| x.len() > 1) }
fn rest10(t: &str) -> Vec<&str> { let mut v = vec![]; for p in t.split(|c: char| c.is_whitespace()) { if let Some(x) = (p.len() > 3).then_some(p) { v.push(x); } } v }
fn rest12(t: &str) -> Vec<&str> { t.split(|c: char| c.is_whitespace()).filter_map(|p| (p.len() > 3).then_some(p)).collect() }
fn rest15(t: &str) -> Option<&str> { let r = t.trim_start_matches(char::is_numeric); (r.len() > 3).then_some(r) }
fn any1(x: &str) -> bool { let l = x.to_lowercase(); l.split(|c: char| c == ' ').any(|t| t == "a") }
fn any2(x: &str) -> bool { let l = vec!["a", x].join(" "); l.split(|c: char| c == ' ').any(|t| ["b"].contains(&t)) }
fn all3(x: &str) -> Vec<String> { let mut o = vec![]; for w in x.lines() { let k = w.to_uppercase(); if let Some((a, _)) = k.split_once(|c: char| c == ' ') { o.push(a.to_string()); } } o }
fn main() {
    println!("{} {} {:?}", any1("A b"), any2("b"), all3("a b\nc d"));
    let t = format!("{}{}", 12, " a text, long enough for the heap");
    println!("{:?}", rest01(&t));
    println!("{:?}", rest02(&t));
    println!("{:?}", rest04(&t));
    println!("{:?}", rest05(&t));
    println!("{:?}", rest07(&t));
    println!("{:?}", rest08(&t));
    println!("{:?}", rest09(&t));
    println!("{:?}", rest10(&t));
    println!("{:?}", rest12(&t));
    println!("{:?}", rest15(&t));
}
