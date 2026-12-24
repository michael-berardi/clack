// What map_or and the like give is the reference that the closure gives, not a copy that ends with the function.
struct P { v: Vec<i64>, n: Option<Vec<i64>> }
fn g1<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let mut r = Some(1).map_or(z, |_| &o[1]); if !c { r = z; } r }
fn g2<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = Some(1).map_or(z, |i: usize| &o[i]); r }
fn g3<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = Some(1).map_or_else(|| z, |i: usize| &o[i]); r }
fn g4<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = Some(1).map_or(z, |_| &p.v); r }
fn g5<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = Some(1).map(|_| &p.v).unwrap_or(z); r }
fn g6<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = p.n.as_ref().map_or(z, |x| x); r }
fn g7<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = Some(1).map_or(z, |_| p.n.as_ref().unwrap()); r }
fn g8<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = Some(1).map_or(z, |_| { let q = &p.v; q }); r }
fn g9<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = o.first().map_or(z, |x| x); r }
fn g10<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { Some(1).map_or(z, |_| &p.v) }
fn g11<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let mut r = z; r = Some(1).map_or(z, |_| &o[0]); r }
fn g12<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = match Some(1) { Some(_) => &o[1], None => z }; r }
fn g13<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = c.then(|| &o[1]).unwrap_or(z); r }
fn g14<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = Some(1).and_then(|i: usize| o.get(i)).unwrap_or(z); r }
fn g15<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = if let Some(i) = Some(1usize) { &p.v } else { z }; r }
fn g16<'a>(o: &'a Vec<Vec<i64>>, p: &'a P, z: &'a Vec<i64>, c: bool) -> &'a Vec<i64> { let r = Ok::<usize, i64>(1).map_or(z, |i| &o[i]); r }
fn main() {
    let o = vec![vec![1], vec![2, 3]]; let p = P { v: vec![5], n: Some(vec![6]) }; let w = vec![7];
    println!("{:?}", g1(&o, &p, &w, true));
    println!("{:?}", g2(&o, &p, &w, true));
    println!("{:?}", g3(&o, &p, &w, true));
    println!("{:?}", g4(&o, &p, &w, true));
    println!("{:?}", g5(&o, &p, &w, true));
    println!("{:?}", g6(&o, &p, &w, true));
    println!("{:?}", g7(&o, &p, &w, true));
    println!("{:?}", g8(&o, &p, &w, true));
    println!("{:?}", g9(&o, &p, &w, true));
    println!("{:?}", g10(&o, &p, &w, true));
    println!("{:?}", g11(&o, &p, &w, true));
    println!("{:?}", g12(&o, &p, &w, true));
    println!("{:?}", g13(&o, &p, &w, true));
    println!("{:?}", g14(&o, &p, &w, true));
    println!("{:?}", g15(&o, &p, &w, true));
    println!("{:?}", g16(&o, &p, &w, true));
}
