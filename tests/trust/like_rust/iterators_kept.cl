// Iterators that are kept: in a field, in a tuple, or handed on by `&mut`. std's names for their types mean those of the library.
mod m0 {
    pub fn run() { let a = [1, 2, 3]; let it = a.iter(); let t = (it, 1); println!("{}", t.0.count()); }
}
mod m1 {
    pub fn run() { let a = [1, 2, 3]; let mut t = (a.iter(), 1); println!("{:?} {:?}", t.0.next(), t.0.next()); println!("{}", t.0.map(|x| x * 2).sum::<i32>()); }
}
mod m2 {
    struct S<'a> { it: std::str::Chars<'a>, n: usize } impl<'a> S<'a> { fn go(&mut self) -> Option<char> { self.n += 1; self.it.next() } }
    pub fn run() { let mut s = S { it: "abcd".chars(), n: 0 }; println!("{:?} {:?} {}", s.go(), s.go(), s.n); println!("{}", s.it.as_str()); println!("{}", s.it.count()); }
}
mod m3 {
    struct S<'a> { it: std::iter::Peekable<std::str::Chars<'a>> } impl<'a> S<'a> { fn word(&mut self) -> String { let mut o = String::new(); while let Some(c) = self.it.peek() { if *c == ' ' { break; } o.push(*c); self.it.next(); } while self.it.peek() == Some(&' ') { self.it.next(); } o } }
    pub fn run() { let mut s = S { it: "ab  cd e".chars().peekable() }; println!("{}|{}|{}|{}", s.word(), s.word(), s.word(), s.word()); }
}
mod m4 {
    struct S<'a> { it: std::slice::Iter<'a, String>, back: std::vec::IntoIter<i32> }
    pub fn run() { let v = vec!["a".to_string(), "b".to_string()]; let mut s = S { it: v.iter(), back: vec![1, 2, 3].into_iter() }; println!("{:?} {:?} {:?}", s.it.next(), s.back.next(), s.back.next_back()); println!("{:?}", s.it.next().map(|x| x.len())); println!("{:?} {:?}", s.it.next(), s.back.collect::<Vec<_>>()); }
}
mod m5 {
    use std::iter::Peekable; use std::str::Chars;
    struct Lexer<'a> { chars: Peekable<Chars<'a>>, line: u32 }
    impl<'a> Lexer<'a> { fn new(s: &'a str) -> Self { Lexer { chars: s.chars().peekable(), line: 1 } } fn number(&mut self) -> Option<u32> { let mut n = None; while let Some(d) = self.chars.peek().and_then(|c| c.to_digit(10)) { n = Some(n.unwrap_or(0) * 10 + d); self.chars.next(); } if let Some('\n') = self.chars.peek() { self.line += 1; } self.chars.next_if(|c| c.is_whitespace()); n } }
    pub fn run() { let mut l = Lexer::new("12 345\n6"); println!("{:?} {:?} {:?} {:?} line {}", l.number(), l.number(), l.number(), l.number(), l.line); }
}
mod m6 {
    use std::iter::{Peekable, Enumerate}; struct S<'a> { it: Enumerate<std::str::Lines<'a>>, p: Peekable<std::vec::IntoIter<String>> }
    pub fn run() { let mut s = S { it: "x\ny\nz".lines().enumerate(), p: vec!["q".to_string(), "r".to_string()].into_iter().peekable() }; println!("{:?} {:?}", s.it.next(), s.p.peek()); for (i, l) in s.it { println!("{} {}", i, l); } println!("{:?} {:?}", s.p.next(), s.p.next()); println!("{:?}", s.p.peek().is_none()); }
}
mod m7 {
    struct P<I: Iterator<Item = char>> { it: std::iter::Peekable<I>, n: i32 }
    impl<I: Iterator<Item = char>> P<I> { fn w(&mut self) -> Option<char> { self.n += 1; self.it.peek(); self.it.next() } }
    pub fn run() { let mut p = P { it: "abc".chars().peekable(), n: 0 }; println!("{:?} {:?} {}", p.w(), p.w(), p.n); }
}
mod m8 {
    struct Q<I> { it: I } impl<I: Iterator<Item = char>> Q<I> { fn w(&mut self) -> Option<char> { self.it.next() } }
    pub fn run() { let mut p = Q { it: "abc".chars() }; println!("{:?} {:?} {}", p.w(), p.w(), p.it.count()); }
}
mod m9 {
    use std::iter::Peekable; use std::str::Chars;
    fn num(it: &mut Peekable<Chars<'_>>) -> i64 { let mut n = 0; while let Some(c) = it.peek() { if let Some(d) = c.to_digit(10) { n = n * 10 + d as i64; it.next(); } else { break; } } n }
    fn sum(it: &mut Peekable<Chars<'_>>) -> i64 { let mut a = num(it); while it.peek() == Some(&'+') { it.next(); a += num(it); } a }
    pub fn run() { let s = "12+30+4".to_string(); let mut it = s.chars().peekable(); println!("{}", sum(&mut it)); println!("{:?}", it.next()); }
}
mod m10 {
    fn num(it: &mut std::str::Chars) -> usize { it.next(); it.as_str().len() }
    pub fn run() { let mut it = "12+30+4".chars(); println!("{} {}", num(&mut it), num(&mut it)); println!("{:?}", it.next()); }
}
mod m11 {
    fn two<'a>(it: &mut impl Iterator<Item = &'a str>) -> Option<String> { let a = it.next()?; let b = it.next()?; Some(format!("{a}{b}")) }
    fn args(mut it: std::slice::Iter<'_, String>) -> usize { let mut n = 0; while let Some(x) = it.next() { n += x.len(); } n }
    pub fn run() { let mut it = "a b c d e".split(' '); println!("{:?} {:?} {:?}", two(&mut it), two(&mut it), two(&mut it)); println!("{}", args(vec!["ab".to_string(), "c".to_string()].iter())); }
}
mod m12 {
    use std::iter::Peekable;
    fn args(it: &mut Peekable<std::vec::IntoIter<String>>) -> Vec<String> { let mut o = vec![]; while let Some(x) = it.next_if(|x| x.starts_with('-')) { o.push(x); } o }
    fn any<I: Iterator<Item = u32>>(it: &mut Peekable<I>) -> u32 { let mut n = 0; while let Some(x) = it.peek() { if *x > 3 { break; } n += x; it.next(); } n }
    pub fn run() { let mut it = vec!["-a".to_string(), "-b".to_string(), "c".to_string()].into_iter().peekable(); println!("{:?} {:?}", args(&mut it), it.collect::<Vec<_>>()); let v = vec![1u32, 2, 5]; let mut p = v.into_iter().peekable(); println!("{} {:?}", any(&mut p), p.next()); }
}
mod m13 {
    pub fn run() { let mut p = vec![1u32, 2, 5].into_iter().peekable(); let r = &mut p; println!("{:?} {:?}", r.peek(), 1); println!("{:?}", r.next()); }
}
mod m14 {
    use std::str::Chars; use std::iter::Peekable; use std::slice::Iter;
    #[derive(Clone)] struct Cur<'a> { c: Chars<'a>, pos: usize }
    impl<'a> Cur<'a> { fn new(s: &'a str) -> Cur<'a> { Cur { c: s.chars(), pos: 0 } } fn first(&self) -> char { self.c.clone().next().unwrap_or('\0') } fn second(&self) -> char { let mut c = self.c.clone(); c.next(); c.next().unwrap_or('\0') } fn bump(&mut self) -> Option<char> { let c = self.c.next()?; self.pos += c.len_utf8(); Some(c) } fn eat(&mut self, f: impl Fn(char) -> bool) { while f(self.first()) && self.c.as_str().len() > 0 { self.bump(); } } }
    struct Toks<'a> { it: Peekable<Iter<'a, String>> } impl<'a> Toks<'a> { fn expr(&mut self) -> i64 { let mut n = self.it.next().unwrap().parse::<i64>().unwrap(); while let Some(op) = self.it.peek() { match op.as_str() { "+" => { self.it.next(); n += self.expr(); } _ => break } } n } }
    pub fn run() { let mut c = Cur::new("héllo 12"); println!("{} {}", c.first(), c.second()); c.eat(|c| c.is_alphabetic()); println!("{} {:?} {}", c.pos, c.c.as_str(), c.clone().bump().unwrap()); let v: Vec<String> = "1 + 2 + 3".split(' ').map(|s| s.to_string()).collect(); let mut t = Toks { it: v.iter().peekable() }; println!("{}", t.expr()); }
}
mod m15 {
    struct Walk { stack: Vec<std::vec::IntoIter<i32>> } impl Iterator for Walk { type Item = i32; fn next(&mut self) -> Option<i32> { while let Some(top) = self.stack.last_mut() { if let Some(x) = top.next() { return Some(x); } self.stack.pop(); } None } }
    struct Zs<'a> { it: std::iter::Zip<std::slice::Iter<'a, i32>, std::str::Chars<'a>>, m: Option<std::str::Lines<'a>> }
    pub fn run() { let mut w = Walk { stack: vec![] }; w.stack.push(vec![1, 2].into_iter()); w.stack.push(vec![3].into_iter()); println!("{:?}", w.collect::<Vec<_>>()); let v = vec![7, 8]; let mut z = Zs { it: v.iter().zip("ab".chars()), m: Some("x\ny".lines()) }; println!("{:?} {:?}", z.it.next(), z.m.as_mut().and_then(|l| l.next())); }
}
mod m16 {
    pub fn run() { let v = vec![3, 4]; let mut o = Some(v.iter().peekable()); if let Some(it) = o.as_mut() { println!("{:?}", it.peek()); it.next(); } println!("{:?}", o.unwrap().next()); let mut l = vec!["ab".chars(), "cd".chars()]; for c in l.iter_mut() { print!("{:?} ", c.next()); } println!("{:?}", l[1].next()); }
}
mod m17 {
    pub fn run() { let t = ([1, 2].map(|x| x + 1), 1); println!("{:?} {}", t.0, t.0.len()); let s = Some([1, 2].map(|x| x * 2)); println!("{:?}", s); let v = vec![1, 2, 3]; let (a, b) = (v.iter().max(), v.iter().map(|x| x * 2).collect::<Vec<_>>()); println!("{:?} {:?}", a, b); let o = Some(5); let q = (o.map(|x| x + 1), o.iter().count()); println!("{:?}", q); for (x, y) in vec![(v.iter(), 1)] { println!("{:?} {}", x.rev().collect::<Vec<_>>(), y); } let p = "a=b=c"; let z = (p.split('=').next(), p.split('=').last()); println!("{:?}", z); }
}
fn main() {
    println!("- 0"); m0::run();
    println!("- 1"); m1::run();
    println!("- 2"); m2::run();
    println!("- 3"); m3::run();
    println!("- 4"); m4::run();
    println!("- 5"); m5::run();
    println!("- 6"); m6::run();
    println!("- 7"); m7::run();
    println!("- 8"); m8::run();
    println!("- 9"); m9::run();
    println!("- 10"); m10::run();
    println!("- 11"); m11::run();
    println!("- 12"); m12::run();
    println!("- 13"); m13::run();
    println!("- 14"); m14::run();
    println!("- 15"); m15::run();
    println!("- 16"); m16::run();
    println!("- 17"); m17::run();
}
