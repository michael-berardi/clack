// `mut s: &str` is a view of its own of the caller's text: moving it on changes nothing there, and nothing is freed twice.
fn a(mut s: &str, n: usize) -> String { let mut out = String::new(); for i in 0..n { if s.is_empty() { break; } out.push_str(&s[..1]); s = &s[1..]; if i == 2 { s = "zz"; } } out }
fn b<'a>(mut s: &'a str, mut t: &'a str) -> (usize, String) { std::mem::swap(&mut s, &mut t); (s.len(), t.to_string()) }
fn c<'a>(mut s: &'a str, keep: &mut Vec<&'a str>) { while let Some(i) = s.find(',') { keep.push(&s[..i]); s = &s[i + 1..]; } keep.push(s); }
fn d(s: &str) -> usize { let own = s.to_uppercase(); let mut s = s; if own.len() > 2 { s = &own; } s.len() }
fn e(s: &str) -> Vec<String> { let mut v = Vec::new(); v.push(s.to_string()); v.push(s.into()); v }
fn main() {
    let t = String::from("a,bc,def"); let mut k = Vec::new(); c(&t, &mut k);
    println!("{} {:?} {:?} {} {:?} {}", a(&t, 6), b(&t, "q"), k, d(&t), e(&t), t);
}
