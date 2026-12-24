struct Row { dead: bool, name: String }
fn read(n: u32, by: &dyn Fn(u32) -> Result<Row, String>) -> Result<String, String> { let row = by(n)?; if row.dead { return Err("dead".into()); } Ok(row.name) }
fn opt(n: u32, by: &dyn Fn(u32) -> Option<Row>) -> usize { match by(n) { Some(r) => r.name.len(), None => 0 } }
fn twice(n: u32, by: impl Fn(u32) -> Result<Row, String>) -> Result<String, String> { let row = by(n)?; if row.dead { return Err("dead".into()); } Ok(row.name) }
fn main() { let two = |_: u32| Err("two".to_string()); println!("{:?}", read(1, &two)); let no = |_: u32| None; println!("{}", opt(1, &no)); let three = |_| Err("three".to_string()); println!("{:?}", twice(1, three)); let four = |n: u32| { if n > 3 { return Err("big".to_string()); } Err("small".into()) }; println!("{:?} {:?}", read(1, &four), read(5, &four)); }
