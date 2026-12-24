fn check(s: &str) -> usize { s.len() }
fn name(s: &str, what: &str) -> Result<(), String> { if s.is_empty() { Err(what.into()) } else { Ok(()) } }
struct R { title: Option<String> }
fn titled(r: &R) -> Result<usize, String> { if let Some(t) = r.title.as_deref() { name(t, "t")?; name(t, "u")?; return Ok(check(t)); } Ok(0) }
fn hint(raw: &str) -> Option<String> {
    let t = raw.trim().trim_matches(|c: char| matches!(c, '\'' | '"'));
    if t.len() < 4 || !t.chars().all(|c| c != ' ') { return None; }
    let (stem, ext) = t.rsplit_once('.')?;
    let u = t; let lower = t.to_ascii_lowercase();
    Some(format!("{stem} {ext} {lower} {} {} {}", t.to_string(), check(u) + check(t), u))
}
fn main() {
    println!("{:?} {:?}", hint("'Ab.cd'"), hint("a"));
    println!("{:?} {:?} {:?}", titled(&R { title: Some("abc".into()) }), titled(&R { title: Some("".into()) }), titled(&R { title: None }));
    let words = ["-a-", "b--"]; let mut all: Vec<&str> = Vec::new();
    for w in words { let t = w.trim_matches(|c| c == '-'); all.push(t); all.push(t); }
    println!("{all:?}");
}
