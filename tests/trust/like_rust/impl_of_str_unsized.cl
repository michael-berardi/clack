use std::fmt::Debug;
trait Say { fn say(&self) -> String; }
impl Say for str { fn say(&self) -> String { format!("str {}", self) } }
impl Say for String { fn say(&self) -> String { format!("String {}", self) } }
fn by<S: Say + ?Sized>(s: &S) -> String { s.say() }
fn w<S>(s: &S) -> usize where S: AsRef<str> + ?Sized { s.as_ref().len() }
fn show<T: ?Sized + Debug>(t: &T) -> String { format!("{:?}", t) }
fn same<T: PartialEq + ?Sized>(a: &T, b: &T) -> bool { a == b }
struct Held<'a, T: ?Sized> { t: &'a T }
impl<'a, T: Say + ?Sized> Held<'a, T> { fn say(&self) -> String { self.t.say() } }
fn main() {
    let s = "abc".to_string();
    println!("{} {} {}", s[1..].say(), by(&s[1..]), by(&s));
    println!("{} {} {}", w("ab"), w(&s), w(&s[1..]));
    println!("{} {} {} {}", show("x"), show(&s), show(&[1, 2][..]), show(&vec![1]));
    println!("{} {} {}", same("a", "a"), same(&s, &"abc".to_string()), same(&s[..1], "a"));
    println!("{} {}", Held { t: "q" }.say(), Held { t: &s }.say());
    let d: &dyn Debug = &s; println!("{}", show(d));
}
