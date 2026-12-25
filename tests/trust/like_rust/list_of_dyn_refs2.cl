trait B { fn n(&self) -> usize; }
impl B for String { fn n(&self) -> usize { self.len() } }
impl B for i32 { fn n(&self) -> usize { 1 } }
fn main() { let s = "abc".to_string(); let a: [&dyn B; 2] = [&s, &5i32]; println!("{}", a[0].n() + a[1].n()); let v: &[&dyn B] = &[&s, &5i32]; println!("{}", v[0].n()); let w: Vec<&dyn B> = vec![&s, &5i32]; println!("{}", w[1].n()); }
