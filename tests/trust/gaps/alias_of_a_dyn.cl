use std::fmt::Display;
type Shown<T> = Vec<(T, Box<dyn Display + Send>)>;
type One = Box<dyn Display + Send>;
fn main() { let v: Shown<i32> = vec![(1, Box::new(5)), (2, Box::new("x"))]; for (a, b) in &v { println!("{} {}", a, b); } let o: One = Box::new(3); println!("{}", o); }
