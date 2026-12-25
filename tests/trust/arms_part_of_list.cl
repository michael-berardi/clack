struct Node { items: Vec<i64>, spare: Vec<i64> }
fn pick(n: &Node, k: i64) -> i64 {
    let s = if k == 0 { &n.items[1..] } else { &n.spare };
    s.iter().sum::<i64>() + s.len() as i64
}
fn pick2(n: &Node, k: i64) -> i64 {
    let s = if k == 0 { &n.items } else if k == 1 { &n.items[1..] } else { n.spare.as_slice() };
    s.iter().sum::<i64>() + s.len() as i64
}
fn arms(o: Option<&[i64]>, v: &Vec<i64>) -> i64 {
    let s = match o { Some(x) => x, None => v };
    s.iter().sum()
}
fn nested(o: Option<&[i64]>, v: &Vec<i64>, k: i64) -> i64 {
    let s: &[i64] = match k { 0 => v, 1 => { if let Some(x) = o { x } else { v } } _ => &[] };
    s.iter().sum()
}
fn ret(o: Option<&[i64]>, v: &Vec<i64>) -> i64 { let t = give(o, v); t[0] + t.len() as i64 }
fn give<'a>(o: Option<&'a [i64]>, v: &'a Vec<i64>) -> &'a [i64] { match o { Some(x) => x, None => v } }
fn deep(k: i64, v: &Vec<i64>, w: &Vec<i64>) -> usize {
    let s = match k { 0 => if v.len() > 1 { if w.len() > 1 { &w[1..] } else { v } } else { w }, 1 => { let q = &v[1..]; q } _ => w };
    s.len()
}
fn shown<T: std::fmt::Debug>(v: &Vec<T>, k: usize) { let s = if k == 0 { &v[1..] } else { v }; println!("{:?}", s); }
fn changed() {
    let mut v = vec![3i64, 1, 2];
    let mut w = vec![9i64, 8];
    for k in 0..2 { let s = if k == 0 { &mut v[1..] } else { &mut w }; s.sort(); s[0] = 40; }
    println!("{:?} {:?}", v, w);
}
fn main() {
    let n = Node { items: vec![1, 2, 3], spare: vec![10, 20] };
    println!("{} {}", pick(&n, 0), pick(&n, 1));
    println!("{} {} {}", pick2(&n, 0), pick2(&n, 1), pick2(&n, 2));
    println!("{} {}", arms(Some(&n.items[1..]), &n.spare), arms(None, &n.spare));
    for k in 0..3 { println!("{} {}", nested(Some(&n.items[2..]), &n.spare, k), nested(None, &n.spare, k)); }
    println!("{} {}", ret(None, &n.items), ret(Some(&n.spare), &n.items));
    println!("{} {} {}", deep(0, &n.items, &n.spare), deep(1, &n.items, &n.spare), deep(2, &n.items, &n.spare));
    shown(&vec![1i64, 2, 3], 0);
    shown(&vec!["a", "b"], 1);
    changed();
    let mut s = if n.items.len() == 3 { &n.items[1..] } else { &n.spare };
    println!("{:?}", s);
    s = &n.spare;
    println!("{:?}", s);
}
