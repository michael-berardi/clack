// CL4004
use std::collections::HashMap; use std::rc::Rc;
#[derive(Debug)] struct P { s: String, v: Vec<i64> }
impl P { fn name(&self) -> &str { &self.s } fn grow(&mut self) { self.s.push('x'); self.v.push(1); } }
struct S<'a> { r: &'a str }
impl<'a> S<'a> { fn get(&self) -> &'a str { self.r } }
enum Q<'a> { A(&'a str), B }
fn id(x: &str) -> &str { x }
fn id2<'a, 'b>(x: &'b &'a str) -> &'b &'a str { x }
fn one_of<'a>(c: bool, a: &'a str, b: &'a str) -> &'a str { if c { a } else { b } }
fn show(x: &str) { println!("{:?}", x); }
fn show_o(_: &String) { println!("owner"); }

fn main() { let c = std::env::args().count() > 0; let d = "lasts and lasts and lasts".to_string(); let k: i64 = 9; let w: Vec<i64> = vec![7, 8]; let a2: [i64; 2] = [7, 8]; let t2 = (d.clone(), 9i64); let o2 = Some(d.clone()); let p = P { s: d.clone(), v: vec![] }; if p.v.len() + d.len() + k as usize + w.len() + a2.len() + t2.0.len() + o2.iter().count() == 0 || !c { return; }
    let o: String = format!("ab cdefghijklmnopqrstuvwxyz{}", 1); let r = Some(&&o[1..]).cloned().unwrap(); drop(o); show(r);
}
