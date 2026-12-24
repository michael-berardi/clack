fn last<T>(v: &Vec<Vec<T>>) -> &Vec<T> { let mut q = &v[0]; for x in v { q = x; } q }
fn big<T: PartialOrd>(v: &Vec<Vec<T>>) -> &[T] { let mut q = &v[0][..]; for x in v { if x[0] > q[0] { q = x; } } q }
struct B<T> { rows: Vec<Vec<T>> }
impl<T> B<T> { fn longest(&self) -> &Vec<T> { let mut q = &self.rows[0]; for x in &self.rows { if x.len() > q.len() { q = x; } } q } fn end(&self) -> Option<&Vec<T>> { let mut q = None; for x in self.rows.iter() { q = Some(x); } q } }
fn main() { let s = vec![vec![1], vec![2, 3]]; println!("{:?} {:?}", last(&s), big(&s)); let b = B { rows: vec![vec!["a".to_string()], vec!["b".to_string(), "c".to_string()]] }; println!("{:?} {:?}", b.longest(), b.end()); }
