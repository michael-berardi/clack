use std::fmt;
#[derive(Debug, Clone, PartialEq)]
struct Stack<T> { items: Vec<T> }
impl<T> Stack<T> {
    fn new() -> Self { Stack { items: Vec::new() } }
    fn push(&mut self, t: T) { self.items.push(t); }
    fn pop(&mut self) -> Option<T> { self.items.pop() }
    fn len(&self) -> usize { self.items.len() }
}
#[derive(Debug, Clone, PartialEq)]
enum Either<A, B> { Left(A), Right(B) }
fn biggest<T: PartialOrd + Copy>(v: &[T]) -> T { let mut m = v[0]; for x in v { if *x > m { m = *x; } } m }
fn pair<A, B>(a: A, b: B) -> (A, B) { (a, b) }
fn main() {
    let mut s = Stack::new(); s.push(1); s.push(2);
    println!("{} {:?}", s.len(), s.pop());
    let mut t: Stack<String> = Stack::<String>::new(); t.push("x".to_string());
    println!("{:?}", t);
    println!("{} {}", biggest(&[1, 9, 3]), biggest(&[1.5, 0.5]));
    let e: Either<i64, String> = Either::Right("r".to_string());
    match &e { Either::Left(n) => println!("L{}", n), Either::Right(s) => println!("R{}", s) }
    let p = pair("a", 3); println!("{} {}", p.0, p.1);
}
