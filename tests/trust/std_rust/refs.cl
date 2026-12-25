use std::path::Path;
struct P { n: i64, name: String }
struct V { v: Vec<i64> }
impl V { fn get(&self, i: i64) -> &i64 { match self.v.first() { Some(x) if i == 0 => x, _ => &-3 } } }
fn small(a: &u8, b: &f64, c: &bool, d: &char) -> String { format!("{} {} {} {}", a, b, c, d) }
fn opt(o: Option<&i64>) -> i64 { *o.unwrap_or(&9) }
fn pick(c: bool) -> &'static i64 { if c { &1 } else { &2 } }
fn a(v: &Vec<i64>, c: bool) -> i64 { let z: &i64 = if c { &v[0] } else { &5 }; let k = v[0] * 3; let j = k * 7; j + *z }
fn b(v: &Vec<i64>, c: bool) -> i64 { let d = 9; let z = if c { &v[0] } else { &d }; let k = v[0] * 3; let j = k * 7; j + *z }
fn d(v: &Vec<i64>, n: i64) -> i64 { let z = match n { 0 => &v[0], 1 => &(v[1]), _ => &-1 }; let k = v[0] * 3; let j = k * 7; j + *z }
fn main() {
    let l = vec![1, 2]; println!("{} {} {} {} {} {} {}", a(&l, true), a(&l, false), b(&l, true), b(&l, false), d(&l, 0), d(&l, 1), d(&l, 5));
    let v = V { v: vec![4] }; println!("{} {}", v.get(0), v.get(1));
    println!("{}", small(&5, &-2.5, &true, &'x'));
    let p = P { n: 1, name: "a".to_string() }; println!("{} {} {}", p.n, p.name, Path::new("a").display());
    println!("{} {} {} {}", opt(None), opt(Some(&3)), pick(true), pick(false));
    let mut total = 0; for i in 0..3 { let r = if i == 1 { &100 } else { &i }; total += *r; } println!("{}", total);
    let m = &mut 5; *m += 1; println!("{}", m);
}
