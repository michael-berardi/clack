struct P<'a> { src: &'a str, pos: usize }
impl<'a> P<'a> {
    fn rest(&self) -> &'a str { &self.src[self.pos..] }
    fn word(&mut self) -> Option<&'a str> {
        let r = self.rest().trim_start(); if r.is_empty() { return None; }
        let start = self.src.len() - r.len(); let end = r.find(' ').unwrap_or(r.len()); self.pos = start + end; Some(&r[..end])
    }
}
fn main() { let s = String::from("one two  three"); let mut p = P { src: &s, pos: 0 }; let mut all: Vec<&str> = Vec::new(); while let Some(w) = p.word() { all.push(w); } println!("{:?}", all); }
