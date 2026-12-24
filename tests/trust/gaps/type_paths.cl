mod time { #[derive(Debug, Clone, Copy, PartialEq)] pub struct Utc; #[derive(Debug, Clone, PartialEq)] pub struct Date<Z> { pub at: i64, pub zone: Option<Z> }
  impl From<i64> for Date<Utc> { fn from(at: i64) -> Self { Date { at, zone: Some(Utc) } } }
  impl<Z> Date<Z> { pub fn none() -> Date<Z> { Date { at: 0, zone: None } } pub fn at(&self) -> i64 { self.at } } }
fn main() {
    println!("{}", time::Date::<time::Utc>::from(5).at());
    let d = crate::time::Date::<i64>::none();
    println!("{:?}", d);
}
