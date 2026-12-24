struct P { n: String, k: i64 }
fn f1<'a>(p: &'a P) -> &'a String { let b = &p.n; b }
fn f2<'a>(p: &'a [P]) -> &'a P { let mut b = &p[0]; for x in p { if x.k > b.k { b = x; } } b }
fn f3<'a>(p: &'a [P]) -> &'a String { let b = &p[1].n; b }
fn f4<'a>(p: &'a [i64]) -> &'a i64 { let mut b = &p[0]; for x in p { if *x > *b { b = x; } } b }
fn f5<'a>(p: &'a P) -> &'a P { let b = p; b }
fn main() {
  let v = vec![P { n: "a".to_string(), k: 1 }, P { n: "b".to_string(), k: 2 }];
  println!("{}", f1(&v[0])); println!("{}", f2(&v).n); println!("{}", f3(&v)); println!("{}", f4(&[1, 5, 3])); println!("{}", f5(&v[1]).n);
}
