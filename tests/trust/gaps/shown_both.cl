use std::fmt::{self, Debug, Display};
struct Q; impl Display for Q { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { write!(f, "D") } } impl Debug for Q { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { write!(f, "G") } }
trait Both: Display + Debug {} impl Both for Q {} impl Both for String {}
struct A(Box<dyn Both>); impl Display for A { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { Display::fmt(&self.0, f)?; write!(f, "|")?; Debug::fmt(&self.0, f) } }
struct B<'a>(&'a dyn Both); impl<'a> Display for B<'a> { fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result { Display::fmt(self.0, f)?; write!(f, "|{:?}|{}|", self.0, self.0)?; Debug::fmt(self.0, f) } }
fn main() { n(); println!("{} {}", A(Box::new(Q)), A(Box::new("s".to_string()))); println!("{} {}", B(&Q), B(&"t".to_string())); }
fn m(x: &mut dyn Both) -> String { format!("{} {:?}", x, x) }
#[allow(dead_code)] fn n() { println!("{}", m(&mut Q)); }
