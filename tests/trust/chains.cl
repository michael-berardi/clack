fn f(a: Option<i64>, b: Option<i64>) -> i64 { if let Some(x) = a && x > 0 && let Some(y) = b { x + y } else if let Some(x) = a && x < 0 { -1 } else { 0 } }
#[total]
fn t(a: Option<i64>) -> i64 { if a.is_some() && let Some(x) = a { x } else { 7 } }
fn main() {
    println!("{} {} {} {} {}", f(Some(1), Some(2)), f(Some(0), Some(2)), f(Some(-3), None), f(None, None), t(None));
    let mut v = vec![1, 2, 3, 4];
    let mut n = 0;
    'w: while let Some(x) = v.pop() && x > 1 { n += 1; if x == 4 { continue; } if x == 2 { break 'w; } print!("{} ", x); }
    println!("{} {:?}", n, v);
    for i in 0..3 {
        if i > 0 && let Some(z) = Some(i) { if z == 2 { break; } print!("z{} ", z); }
    }
    let s = if 1 > 0 && let Some(q) = Some(String::from("q")) && q.len() == 1 { q } else { String::new() };
    println!("{}", s);
    kept(Some(8));
}

#[derive(Clone, Copy)]
struct C { x: i64 }
struct W { c: C, s: String }
/* matching what only gives `Copy` values leaves it usable */
fn kept(a: Option<i64>) {
    if let Some(x) = a { print!("{} ", x); }
    if let Some(y) = a { print!("{} ", y); }
    let pair = (1, 2); let (l, r) = pair; print!("{} {} {} ", l, r, pair.0);
    let w = W { c: C { x: 3 }, s: String::from("s") }; let W { c, .. } = w; println!("{} {}", c.x, w.s);
}
