// A `let mut r = &l[0];` that is given other references later, and is returned: it is where the element is, not a copy in the function.
use std::collections::HashMap;
struct N { v: Vec<i64> }
fn second(s: &Option<Vec<Vec<i64>>>) -> &Vec<i64> { let l = s.as_ref().unwrap(); let mut r = &l[0]; if l.len() > 1 { r = &l[1]; } r }
fn last(s: &Option<Vec<Vec<i64>>>) -> &Vec<i64> { let l = s.as_ref().unwrap(); let mut r = l.first().unwrap(); for x in l { r = x; } r }
fn biggest(s: &Option<Vec<N>>) -> &N { let l = s.as_ref().unwrap(); let mut r = &l[0]; for x in l { if x.v.len() > r.v.len() { r = x; } } r }
fn inside(s: &Option<Vec<N>>) -> &Vec<i64> { let l = s.as_ref().unwrap(); let mut r = &l[0].v; for x in l { r = &x.v; } r }
fn of_map(s: &HashMap<i64, Vec<Vec<i64>>>) -> &Vec<i64> { let l = s.get(&1).unwrap(); let mut r = &l[0]; for x in l { r = x; } r }
fn number(l: &[i64]) -> &i64 { let mut r = &l[0]; for x in l { if x > r { r = x; } } r }
fn fill(n: i64) -> Vec<i64> { (0..n).map(|x| x * 7).collect() }
fn main() {
    let s = Some(vec![fill(2), fill(3)]); let n = Some(vec![N { v: fill(1) }, N { v: fill(4) }, N { v: fill(2) }]);
    let (a, b, c, d) = (second(&s), last(&s), biggest(&n), inside(&n));
    let mut m = HashMap::new(); m.insert(1, vec![fill(5), fill(6)]); let e = of_map(&m);
    let l = [3, 9, 4]; let f = number(&l);
    let other = fill(50); println!("{}", other.len());
    println!("{:?} {:?} {:?} {:?} {:?} {}", a, b, c.v, d, e, f);
    let o = s.as_ref().unwrap(); let mut r = &o[0]; for x in o { r = x; } println!("{:?} {}", r, std::ptr::eq(r, &o[1]));
}
