fn bytes(s: &str) -> &[u8] { s.as_bytes() }
struct L<'a> { b: &'a [u8], at: usize }
impl<'a> L<'a> { fn new(s: &'a str) -> L<'a> { L { b: s.as_bytes(), at: 0 } } fn next(&mut self) -> Option<u8> { let c = self.b.get(self.at).copied(); self.at += 1; c } }
fn junk() -> usize { let v: Vec<String> = (0..9).map(|i| format!("junk{i}")).collect(); v.len() }
fn main() {
    let t = "one two three four five six seven".to_string();
    let b = bytes(&t[4..7]); println!("{} {:?}", junk(), b);
    let mut l = L::new(&t[8..13]); junk(); while let Some(c) = l.next() { print!("{} ", c); } println!();
    let w = t.split(' ').nth(3).unwrap().as_bytes(); println!("{} {:?}", junk(), w);
    let all: Vec<&[u8]> = t.split(' ').map(|p| p.as_bytes()).collect(); println!("{} {}", junk(), all.iter().map(|b| b.len()).sum::<usize>());
    println!("{:?}", all[6]);
    let p = &t[4..7]; for b in p.bytes() { print!("{b} "); } println!("{}", p.bytes().rev().map(|b| b as char).collect::<String>());
}
