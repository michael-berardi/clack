#[derive(Debug, Clone, Copy, PartialEq)]
enum K<'a> { W(&'a str), P { a: &'a str, n: usize }, E }
#[derive(Debug, Clone)]
struct H<'a> { k: K<'a>, t: (usize, &'a str), o: Option<&'a str>, v: Vec<&'a str> }
fn mk(s: &str) -> Vec<&str> { let v: Vec<&str> = s.split(' ').map(|x| x.trim()).collect(); v }
fn hold<'a>(v: &Vec<&'a str>) -> H<'a> { H { k: K::W(v[0]), t: (1, v[1]), o: Some(v[0]), v: vec![v[1], v[0], "lit"] } }
fn swap<'a>(h: H<'a>) -> H<'a> { let k = K::P { a: h.t.1, n: h.v.len() }; let mut v = h.v.clone(); v.push(h.o.unwrap()); H { k, t: (h.t.0 + 1, h.v[2]), o: h.v.last().copied(), v } }
fn pick<'a>(h: &H<'a>, i: usize) -> &'a str { match i { 0 => match h.k { K::W(w) => w, K::P { a, .. } => a, K::E => "" }, 1 => h.t.1, 2 => h.o.unwrap_or("none"), n => h.v[n - 3] } }
fn main() {
    let s = String::from("one two"); let mut all: Vec<&str> = Vec::new(); let last;
    { let h = hold(&mk(&s)); println!("{:?}", h); let c = h.clone(); let g = swap(c); println!("{:?}", g);
      for i in 0..6 { all.push(pick(&h, i)); all.push(pick(&g, i)); } let two = [h.clone(), g.clone()]; last = two[1].v[0]; for q in &two { all.push(q.t.1); if let Some(x) = q.o { all.push(x); } if q.k == K::E { all.push("e"); } } }
    println!("{:?} {}", all, last);
    let mut best: Option<(&str, usize)> = None; for w in s.split(' ') { if best.map_or(true, |b| w.len() >= b.1) { best = Some((w, w.len())); } } println!("{:?}", best);
    let (a, b) = match s.split_once(' ') { Some((x, y)) if x.len() > 5 => (x, y), Some((x, _)) => (&x[1..], x), None => ("", "") }; println!("{a} {b}");
    let mut st: Vec<&str> = vec![]; for w in s.split(' ') { if let Some(top) = st.last() { if top.len() == w.len() { let t = st.pop().unwrap(); st.push(w); st.push(t); continue; } } st.push(w); } println!("{:?}", st);
}
