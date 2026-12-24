struct L<'a> { src: &'a str, last: Option<&'a str> }
impl<'a> L<'a> { fn next(&mut self) -> &'a str { let i = self.src; let r = &i[1..]; self.last = Some(&i[..1]); r } }
fn main() { let mut l = L { src: "\"abc", last: None }; println!("{}", l.next()); println!("{:?}", l.last); }
