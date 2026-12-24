// `Chars` in a struct goes through the text itself, so what is left of it lasts as long as the text.
mod m0 {
    struct S<'a> { it: std::str::Chars<'a>, p: std::iter::Peekable<std::str::Chars<'a>> }
    impl<'a> S<'a> { fn rest(&self) -> &'a str { self.it.as_str() } fn word(&mut self) -> &'a str { let all = self.it.as_str(); let mut n = 0; while let Some(c) = self.it.clone().next() { if c == ' ' { break; } n += c.len_utf8(); self.it.next(); } &all[..n] } }
    pub fn run() { let text = String::from("héllo big wörld"); let mut out: Vec<&str> = vec![]; let r; { let mut s = S { it: text.chars(), p: "x".chars().peekable() }; out.push(s.word()); s.it.next(); out.push(s.word()); s.it.next(); r = s.rest(); println!("{:?}", s.p.next()); } for i in 0..3 { let _j = format!("junk junk {}", i); } println!("{:?} {}", out, r); }
}
mod m1 {
    struct Chars2<'a> { s: &'a str, i: usize, end: usize }
    fn chars2<'a>(s: &'a str) -> Chars2<'a> { Chars2 { s: s, i: 0, end: s.len() } }
    impl<'a> Chars2<'a> { fn as_str(&self) -> &'a str { &self.s[self.i..self.end] } }
    impl<'a> Clone for Chars2<'a> { fn clone(&self) -> Chars2<'a> { Chars2 { s: self.s, i: self.i, end: self.end } } }
    impl<'a> Iterator for Chars2<'a> { type Item = char; fn next(&mut self) -> Option<char> { if self.i >= self.end { return None; } let b = self.s.as_bytes(); let c = b[self.i] as u32; let mut n: usize = 1; let mut x = c; if c >= 0xF0 { n = 4; x = c & 7; } else if c >= 0xE0 { n = 3; x = c & 15; } else if c >= 0xC0 { n = 2; x = c & 31; } for k in 1..n { x = (x << 6) | (b[self.i + k] as u32 & 63); } self.i += n; char::from_u32(x) } }
    impl<'a> DoubleEndedIterator for Chars2<'a> { fn next_back(&mut self) -> Option<char> { if self.i >= self.end { return None; } let b = self.s.as_bytes(); let mut at = self.end - 1; while b[at] & 0xC0 == 0x80 { at -= 1; } let mut one = Chars2 { s: self.s, i: at, end: self.end }; self.end = at; one.next() } }
    struct S<'a> { it: Chars2<'a> }
    impl<'a> S<'a> { fn rest(&self) -> &'a str { self.it.as_str() } fn word(&mut self) -> &'a str { let all = self.it.as_str(); let mut n = 0; while let Some(c) = self.it.clone().next() { if c == ' ' { break; } n += c.len_utf8(); self.it.next(); } &all[..n] } }
    pub fn run() { let text = String::from("héllo big wörld"); let mut out: Vec<&str> = vec![]; let r; { let mut s = S { it: chars2(&text) }; out.push(s.word()); s.it.next(); out.push(s.word()); s.it.next(); r = s.rest(); println!("{:?}", s.it.next_back()); } for i in 0..3 { let _j = format!("junk junk {}", i); } println!("{:?} {}", out, r); println!("{}", chars2("a€😀b").rev().collect::<String>()); }
}
mod m2 {
    use std::str::Chars; use std::iter::Peekable; use std::slice::Iter;
    #[derive(Clone)] struct Cur<'a> { c: Chars<'a>, pos: usize }
    impl<'a> Cur<'a> { fn new(s: &'a str) -> Cur<'a> { Cur { c: s.chars(), pos: 0 } } fn first(&self) -> char { self.c.clone().next().unwrap_or('\0') } fn second(&self) -> char { let mut c = self.c.clone(); c.next(); c.next().unwrap_or('\0') } fn bump(&mut self) -> Option<char> { let c = self.c.next()?; self.pos += c.len_utf8(); Some(c) } fn eat(&mut self, f: impl Fn(char) -> bool) { while f(self.first()) && self.c.as_str().len() > 0 { self.bump(); } } }
    struct Toks<'a> { it: Peekable<Iter<'a, String>> } impl<'a> Toks<'a> { fn expr(&mut self) -> i64 { let mut n = self.it.next().unwrap().parse::<i64>().unwrap(); while let Some(op) = self.it.peek() { match op.as_str() { "+" => { self.it.next(); n += self.expr(); } _ => break } } n } }
    pub fn run() { let mut c = Cur::new("héllo 12"); println!("{} {}", c.first(), c.second()); c.eat(|c| c.is_alphabetic()); println!("{} {:?} {}", c.pos, c.c.as_str(), c.clone().bump().unwrap()); let v: Vec<String> = "1 + 2 + 3".split(' ').map(|s| s.to_string()).collect(); let mut t = Toks { it: v.iter().peekable() }; println!("{}", t.expr()); }
}
fn main() {
    println!("- 0"); m0::run();
    println!("- 1"); m1::run();
    println!("- 2"); m2::run();
}
