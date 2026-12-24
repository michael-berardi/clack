use std::fmt::Debug;
#[derive(Debug, Clone)] struct P { x: i64 }
fn main() { let all: Vec<Box<dyn Debug>> = vec![Box::new(P { x: 1 }), Box::new(3)]; println!("{:?}", all); }
