use std::fmt::{Debug, Display};
trait Show { fn show(&self) -> String; }
impl Show for i32 { fn show(&self) -> String { format!("i32 {self}") } }
impl Show for u8 { fn show(&self) -> String { format!("u8 {self}") } }
impl Show for f32 { fn show(&self) -> String { format!("f32 {self}") } }
trait Only { fn only(&self) -> String; }
impl Only for u16 { fn only(&self) -> String { format!("u16 {}", self.leading_zeros()) } }
fn f(a: &dyn Show) { println!("{}", a.show()); }
fn d(a: &dyn Display, b: &dyn Debug) { println!("{a} {b:?}"); }
fn main() {
    f(&5); f(&1.5); f(&7u8); d(&3, &2.5); d(&"x", &'c');
    let one: &dyn Only = &1; println!("{}", one.only());
    let all: [Box<dyn Show>; 3] = [Box::new(1), Box::new(2u8), Box::new(0.5)]; for a in &all { f(a.as_ref()); }
    let list: Vec<&dyn Show> = vec![&4, &5u8]; for a in list { f(a); }
    let n = 9; f(&n); let m: u8 = n as u8 + 1; f(&m);
}
