use std::collections::HashMap; use std::rc::Rc;
#[derive(Debug)] struct P { s: String, v: Vec<i64> }
impl P { fn name(&self) -> &str { &self.s } fn grow(&mut self) { self.s.push('x'); self.v.push(1); } }
struct S<'a> { r: &'a [i64; 2] }
impl<'a> S<'a> { fn get(&self) -> &'a [i64; 2] { self.r } }
enum Q<'a> { A(&'a [i64; 2]), B }
fn id(x: &[i64; 2]) -> &[i64; 2] { x }
fn id2<'a, 'b>(x: &'b &'a [i64; 2]) -> &'b &'a [i64; 2] { x }
fn one_of<'a>(c: bool, a: &'a [i64; 2], b: &'a [i64; 2]) -> &'a [i64; 2] { if c { a } else { b } }
fn show(x: &[i64; 2]) { println!("{:?}", x); }
fn show_o(_: &Vec<[i64; 2]>) { println!("owner"); }
fn back<'a>(o: &'a Vec<[i64; 2]>, z: &'a [i64; 2], c: bool) -> &'a [i64; 2] { Some(&&o[1]).cloned().unwrap() }
fn main() { let c = std::env::args().count() > 0; let d = "lasts and lasts and lasts".to_string(); let k: i64 = 9; let w: Vec<i64> = vec![7, 8]; let a2: [i64; 2] = [7, 8]; let t2 = (d.clone(), 9i64); let o2 = Some(d.clone()); let p = P { s: d.clone(), v: vec![] }; if p.v.len() + d.len() + k as usize + w.len() + a2.len() + t2.0.len() + o2.iter().count() == 0 || !c { return; }
    let o: Vec<[i64; 2]> = vec![[1, 1], [2, 3]]; show(back(&o, &a2, c));
}
