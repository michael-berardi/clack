// A text that comes out of an `Option` or a `Result` is a `String` of its own, also where no type is written: parts of it are lent, not copied.
use std::fs;
fn some(s: &str) -> Option<String> { if s.is_empty() { None } else { Some(s.to_string()) } }
fn fine(s: &str) -> Result<String, String> { Ok(s.to_string()) }
fn longest(p: &str) -> Result<String, String> {
    let s = fs::read_to_string(p).map_err(|e| e.to_string())?;
    let mut best = "";
    for l in s.lines() { if l.len() > best.len() { best = l; } }
    Ok(best.to_string())
}
fn heads(s: &str) -> Option<usize> {
    let s = some(s)?;
    let mut n = 0;
    for w in s.split(" ") { let head = if w.len() > 3 { &w[..3] } else { w }; n += head.len(); }
    Some(n)
}

fn main() {
    let s = some("abcd").unwrap();
    let line = s.as_str();
    let t = if line.len() > 3 { &line[..3] } else { line };
    println!("{}", t);

    let p = "parts_of_an_unwrapped_text.txt";
    fs::write(p, "first line\nab\n\nlast").unwrap();
    let s = fs::read_to_string(p).unwrap();
    for line in s.lines() { let t = if line.len() > 3 { &line[..3] } else { line }; println!("[{}]", t); }
    for line in s.split("\n") { let t = if line.len() > 3 { &line[..3] } else { line }; println!("{} {}", t.len(), t.starts_with("fi")); }
    let s = fs::read_to_string(p).expect("it was written");
    let mut rest = &s[..];
    let mut n = 0;
    while let Some(e) = rest.find("\n") { n += 1; rest = &rest[e + 1..]; }
    println!("{} {}", n, rest);
    println!("{} {:?} {:?}", longest(p).unwrap(), heads("abcdef gh"), heads(""));
    fs::remove_file(p).unwrap();

    let s = fine("k = v = w").expect("fine");
    let mut r = s.as_str();
    while let Some(e) = r.find("= ") { r = &r[e + 2..]; }
    println!("{}", r);
    let kept = some("one two");
    let s = kept.unwrap();
    let t = match s.find(" ") { Some(i) => &s[..i], None => &s };
    println!("{} {}", t, t.len());
    let s = std::env::var("CLACK_NOT_SET_AT_ALL").unwrap_or_default();
    for w in s.split(" ") { let t = if w.len() > 1 { &w[1..] } else { w }; println!("<{}>", t); }
    let s = some("").unwrap_or("x y z".to_string());
    for w in s.split(" ") { let t = if w.len() > 1 { &w[1..] } else { w }; println!("<{}>", t); }
    let mut list = vec!["m n".to_string(), "o pq".to_string()];
    let s = list.pop().unwrap();
    for w in s.split(" ") { let t = if w.len() > 1 { &w[1..] } else { w }; println!("{}", t); }
    if let Ok(s) = fine("in a pattern") { let l = s.as_str(); let t = if l.len() > 4 { &l[..4] } else { l }; println!("{}", t); }
    let Some(s) = some("let else") else { return; };
    let l = s.as_str(); let t = if l.len() > 4 { &l[4..] } else { l }; println!("{}", t);
}
