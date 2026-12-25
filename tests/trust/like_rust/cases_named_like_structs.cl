mod other { pub struct Held { pub a: i64 } pub struct Pair(pub i64, pub i64); pub fn held() -> Held { Held { a: 7 } } }
mod mine {
    pub enum Out { Typed, Held(String), Pair(i64, i64) }
    impl Out {
        pub fn new(n: i64) -> Self { match n { 0 => Self::Typed, 1 => Self::Held("h".to_string()), _ => Self::Pair(n, n) } }
        pub fn show(&self) -> String { match self { Self::Typed => "typed".to_string(), Self::Held(s) => format!("held {s}"), Out::Pair(a, b) => format!("{a} {b}") } }
    }
    pub fn text(o: Out) -> String { match o { Out::Held(reason) => reason, Out::Pair(a, b) => format!("{}", a + b), Out::Typed => String::new() } }
}
use mine::Out as Way;
fn first<T>(x: T, _y: T) -> T { x }
fn main() {
    for n in 0..3 { println!("{} [{}]", Way::new(n).show(), mine::text(Way::new(n))); }
    let other::Pair(a, b) = other::Pair(3, 4);
    let w = first(Way::Held("way".to_string()), mine::Out::Pair(1, 2));
    println!("{} {} {}", a + b, other::held().a, if let Way::Held(x) = w { x } else { "no".to_string() });
}
