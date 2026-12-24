#[derive(Debug)]
struct O { a: Vec<i64> }
struct L<'a> { head: Option<&'a O>, all: Vec<&'a O> }
impl<'a> L<'a> { fn turn(&mut self, x: &'a O) -> Option<&'a O> { self.all.push(x); let was = self.head.take(); self.head = self.all.pop(); was } }
fn main() { let a = O { a: vec![1] }; let b = O { a: vec![2] }; let mut l = L { head: None, all: vec![] }; let x = l.turn(&a); let y = l.turn(&b); println!("{:?} {:?} {:?}", x, y, l.head); let mut v = vec![&a, &b]; v.swap(0, 1); let w = std::mem::replace(&mut v[0], &a); println!("{:?} {:?}", w, v); let mut k: Option<&O> = None; { let g = k.get_or_insert(&a); println!("{:?}", g); } println!("{:?} {:?}", k.replace(&b), k); }
