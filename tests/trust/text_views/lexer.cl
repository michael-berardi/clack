use std::collections::HashMap;
#[derive(Debug, Clone, PartialEq)]
enum Tok<'a> { Word(&'a str), Num(i64), Str(&'a str), Pair(&'a str, usize), End }
#[derive(Debug, Clone)]
struct Lexer<'a> { src: &'a str, pos: usize, last: Option<&'a str> }
impl<'a> Lexer<'a> {
    fn new(src: &'a str) -> Self { Lexer { src, pos: 0, last: None } }
    fn next(&mut self) -> Tok<'a> {
        let rest = self.src[self.pos..].trim_start();
        self.pos = self.src.len() - rest.len();
        if rest.is_empty() { return Tok::End; }
        if let Some(inner) = rest.strip_prefix('"') {
            let end = inner.find('"').unwrap_or(inner.len());
            self.pos += end + 2; self.last = Some(&inner[..end]);
            return Tok::Str(&inner[..end]);
        }
        let end = rest.find(|c: char| c.is_whitespace()).unwrap_or(rest.len());
        let word = &rest[..end];
        self.pos += end; self.last = Some(word);
        match word.parse::<i64>() { Ok(n) => Tok::Num(n), Err(_) => if word.contains(':') { let (a, b) = word.split_once(':').unwrap(); Tok::Pair(a, b.len()) } else { Tok::Word(word) } }
    }
}
fn all(src: &str) -> Vec<Tok> { let mut l = Lexer::new(src); let mut out = Vec::new(); loop { let t = l.next(); if t == Tok::End { break; } out.push(t); } out }
fn longest<'a>(a: &'a str, b: &'a str) -> &'a str { if a.len() >= b.len() { a } else { b } }
fn name(t: &Tok) -> String { match t { Tok::Word(w) => w.to_uppercase(), Tok::Str(s) => s.to_string(), Tok::Num(n) => n.to_string(), Tok::Pair(a, n) => format!("{a}/{n}"), Tok::End => String::new() } }
fn text<'a>(t: &Tok<'a>) -> Option<&'a str> { match t { Tok::Word(w) | Tok::Str(w) => Some(w), Tok::Pair(a, _) => Some(a), _ => None } }
fn header(line: &str) -> Option<(&str, &str)> { let (k, v) = line.split_once(':')?; let k = k.trim(); if k.is_empty() { None } else { Some((k, v.trim())) } }
fn ext(path: &str) -> &str { let file = path.rsplit_once('/').map(|(_, f)| f).unwrap_or(path); match file.rfind('.') { Some(i) if i > 0 => &file[i + 1..], _ => "" } }
fn unquote(s: &str) -> &str { let s = s.trim(); if s.len() >= 2 && s.starts_with('"') && s.ends_with('"') { &s[1..s.len() - 1] } else { s } }
struct Conf { raw: String, name: Option<String> }
impl Conf {
    fn get(&self, key: &str) -> Option<&str> { for line in self.raw.lines() { if let Some((k, v)) = header(line) { if k == key { return Some(v); } } } None }
    fn name(&self) -> &str { match &self.name { Some(n) => n, None => "none" } }
    fn name2(&self) -> &str { self.name.as_deref().unwrap_or("none") }
    fn first(&self) -> &str { self.raw.lines().next().unwrap_or("") }
    fn raw(&self) -> &str { &self.raw }
    fn body(&self) -> &str { self.raw.trim() }
}
fn main() {
    let src = String::from("let  x \"a b\" 42 key:value  end");
    let toks = all(&src);
    println!("{:?}", toks);
    for t in &toks { print!("{} ", name(t)); } println!();
    println!("{:?}", toks.iter().filter_map(|t| text(t)).collect::<Vec<_>>());
    let mut l = Lexer::new(&src); l.next(); let copy = l.clone(); l.next(); println!("{:?} {:?}", l.last, copy);
    let a = String::from("abc"); let r; { let b = String::from("defg"); r = longest(&a, &b).len(); } println!("{r}");
    println!("{:?} {:?} {:?}", header(" Host : example.com "), header("nothing"), header(": x"));
    println!("[{}] [{}] [{}] [{}]", ext("/a/b.tar.gz"), ext("noext"), ext("/x/.hidden"), unquote(" \"q\" "));
    let c = Conf { raw: "name: one\nport: 80\n".to_string(), name: Some("n".to_string()) };
    println!("{:?} {:?} {} {} {} {} {}", c.get("port"), c.get("x"), c.name(), c.name2(), c.first(), c.raw().len(), c.body().len());
    let mut s = String::from("  one two three  ");
    let mut n = 0; { let mut rest = s.trim(); while let Some((w, r)) = rest.split_once(' ') { n += w.len(); rest = r; } n += rest.len(); } s.push('!'); println!("{n} {s}");
    let mut m: HashMap<&str, usize> = HashMap::new(); for w in s.split_whitespace() { *m.entry(w).or_default() += w.len(); } let mut k: Vec<_> = m.keys().copied().collect(); k.sort(); println!("{:?}", k);
    let t = a.trim(); let u = t; let w: String = t.to_string(); let z = t.to_owned() + u; println!("{t}{u}{w}{z}");
    let v = src.trim().split(' ').map(|p| p.trim()).filter(|p| !p.is_empty()).collect::<Vec<&str>>(); println!("{:?}", v);
    let path = " /tmp ".trim(); println!("{}", std::path::Path::new(path).exists());
    let owned: Vec<String> = vec![t.into(), String::from(u)]; println!("{:?}", owned);
}
