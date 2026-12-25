use std::ops::{Index, IndexMut, Deref, DerefMut};
struct Grid<T> { w: usize, d: Vec<T> }
impl<T> Index<(usize, usize)> for Grid<T> { type Output = T; fn index(&self, p: (usize, usize)) -> &T { &self.d[p.1 * self.w + p.0] } }
impl<T> IndexMut<(usize, usize)> for Grid<T> { fn index_mut(&mut self, p: (usize, usize)) -> &mut T { &mut self.d[p.1 * self.w + p.0] } }
struct Row { names: Vec<String>, n: i64 }
struct Book { rows: Vec<Row>, m: Grid<Row> }
impl Index<usize> for Book { type Output = Row; fn index(&self, i: usize) -> &Row { &self.rows[i] } }
impl IndexMut<usize> for Book { fn index_mut(&mut self, i: usize) -> &mut Row { &mut self.rows[i] } }
impl Index<&str> for Book { type Output = String; fn index(&self, k: &str) -> &String { for r in &self.rows { for s in &r.names { if s.starts_with(k) { return s; } } } panic!("none") } }
struct Lock { v: Row }
impl Deref for Lock { type Target = Row; fn deref(&self) -> &Row { println!("d"); &self.v } }
impl DerefMut for Lock { fn deref_mut(&mut self) -> &mut Row { println!("dm"); &mut self.v } }
fn bump(n: &mut i64) { *n += 100; }
fn fill<T: Clone>(g: &mut Grid<T>, x: &T) { for i in 0..g.w { g[(i, 0)] = x.clone(); } }
fn row(k: i64) -> Row { Row { names: vec![format!("n{}", k)], n: k } }
fn main() {
    let mut g = Grid { w: 2, d: vec![0; 4] }; g[(1, 1)] = 7; g[(0, 1)] += 2; println!("{} {} {:?}", g[(1, 1)], g[(0, 1)], g.d);
    g[(0, 0)] = g[(1, 1)] + 1; g[(1, 0)] += g[(0, 0)]; bump(&mut g[(0, 0)]); println!("{:?}", g.d); fill(&mut g, &9); println!("{:?}", g.d);
    let mut b = Book { rows: vec![row(1), row(2)], m: Grid { w: 1, d: vec![row(5)] } };
    b[0].n = 40; b[1].names.push("zed".to_string()); b[1].names[0].push_str("!"); b.m[(0, 0)].names.push("deep".to_string()); b.m[(0, 0)].n += 1;
    println!("{} {:?} {} {:?} {}", b[0].n, b[1].names, b["z"], b.m[(0, 0)].names, b.m[(0, 0)].n);
    let r = &b[1]; println!("{} {}", r.n, r.names.len()); for s in &b[1].names { println!("{}", s); } for s in b[1].names.iter_mut() { s.push_str("?"); } println!("{:?}", b[1].names);
    let mut l = Lock { v: row(3) }; l.n = 4; l.n += 1; l.names.push("x".to_string()); println!("{} {:?}", l.n, l.names); let m = &mut l.names; m.clear(); println!("{}", l.names.len());
}
