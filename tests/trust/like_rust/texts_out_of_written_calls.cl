// The same as references_out_of_written_calls with texts, and arms that give nothing: panic!, return and continue.
struct P { v: String, n: Option<String> }
fn g1<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let mut r = Some(1).map_or(z, |_| &o[1]); if !c { r = z; } r }
fn g2<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = Some(1).map_or(z, |i: usize| &o[i]); r }
fn g3<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = Some(1).map_or_else(|| z, |i: usize| &o[i]); r }
fn g4<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = Some(1).map_or(z, |_| &p.v); r }
fn g5<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = Some(1).map(|_| &p.v).unwrap_or(z); r }
fn g6<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = p.n.as_ref().map_or(z, |x| x); r }
fn g7<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = Some(1).map_or(z, |_| p.n.as_ref().unwrap()); r }
fn g8<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = Some(1).map_or(z, |_| { let q = &p.v; q }); r }
fn g9<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = o.first().map_or(z, |x| x); r }
fn g10<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { Some(1).map_or(z, |_| &p.v) }
fn g11<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let mut r = z; r = Some(1).map_or(z, |_| &o[0]); r }
fn g12<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = match Some(1) { Some(_) => &o[1], None => z }; r }
fn g13<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = c.then(|| &o[1]).unwrap_or(z); r }
fn g14<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = Some(1).and_then(|i: usize| o.get(i)).unwrap_or(z); r }
fn g15<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = if let Some(i) = Some(1usize) { &p.v } else { z }; r }
fn g16<'a>(o: &'a Vec<String>, p: &'a P, z: &'a String, c: bool) -> &'a String { let r = Ok::<usize, i64>(1).map_or(z, |i| &o[i]); r }
fn h1(log: &Vec<String>) -> &String { let line = log.iter().find(|x| x.contains("b")).unwrap_or_else(|| panic!("no")); line }
fn h2(log: &Vec<String>) -> usize { let line = log.first().unwrap_or_else(|| panic!("no")); line.len() }
fn h3(log: &Vec<String>, q: &Vec<String>) -> usize { let line = log.iter().find(|x| x.contains("zz")).unwrap_or_else(|| &q[0]); line.len() }
fn h4(log: &Vec<String>) -> String { let line = log.iter().next().map_or_else(|| panic!("no"), |x| x); line.clone() }
fn h5(log: &Vec<String>) -> Option<&String> { let line = log.last().or_else(|| panic!("no")); line }
fn h6(log: &Vec<String>) -> usize { let line = log.iter().max_by_key(|x| x.len()).unwrap_or_else(|| unreachable!("no")); let again = line; again.len() + line.len() }
fn h7(log: &Vec<(String, i64)>) -> usize { let one = log.iter().find(|x| x.1 == 2).unwrap_or_else(|| panic!("no")); one.0.len() }
fn main() {
    let o = vec!["one".to_string(), "two".to_string()]; let p = P { v: "five".to_string(), n: Some("six".to_string()) }; let w = "seven".to_string();
    println!("{}", g1(&o, &p, &w, true));
    println!("{}", g2(&o, &p, &w, true));
    println!("{}", g3(&o, &p, &w, true));
    println!("{}", g4(&o, &p, &w, true));
    println!("{}", g5(&o, &p, &w, true));
    println!("{}", g6(&o, &p, &w, true));
    println!("{}", g7(&o, &p, &w, true));
    println!("{}", g8(&o, &p, &w, true));
    println!("{}", g9(&o, &p, &w, true));
    println!("{}", g10(&o, &p, &w, true));
    println!("{}", g11(&o, &p, &w, true));
    println!("{}", g12(&o, &p, &w, true));
    println!("{}", g13(&o, &p, &w, true));
    println!("{}", g14(&o, &p, &w, true));
    println!("{}", g15(&o, &p, &w, true));
    println!("{}", g16(&o, &p, &w, true));
    let log: Vec<String> = "a 1\nb 22".lines().map(str::to_owned).collect();
    for want in ["a", "b"] { let line = log.iter().find(|line| line.contains(&format!("{want} "))).unwrap_or_else(|| panic!("{want}: {log:?}")); println!("{line}"); }
    println!("{} {} {} {} {:?} {} {}", h1(&log), h2(&log), h3(&log, &o), h4(&log), h5(&log), h6(&log), h7(&vec![("x".to_string(), 1), ("yyy".to_string(), 2)]));
}
