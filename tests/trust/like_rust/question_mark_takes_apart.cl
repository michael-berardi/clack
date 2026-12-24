fn f(o: Option<(i32, i32)>) -> Result<i32, Box<dyn std::error::Error>> { let (x, y) = o.ok_or("none")?; Ok(x + y) } fn main() { println!("{:?} {}", f(Some((1, 2))).unwrap(), f(None).unwrap_err()); }
