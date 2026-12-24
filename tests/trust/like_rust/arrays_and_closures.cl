fn f() -> Result<[f64; 4], String> { Err("LocalX".into()) } fn solve(a: [[f64; 4]; 4], b: [f64; 4]) -> Option<[f64; 4]> { Some([a[0][0], b[1], 0.0, 1.0]) }
fn main() { let t = match f() { Ok(t) => t, Err(e) if e.starts_with("Local") => [0.0; 4], Err(e) => { println!("{}", e); return; } }; let mut s = 0.0; for (i, x) in t.iter().enumerate() { s += x * i as f64; } println!("{}", s);
 let mut a = [[0.0; 4]; 4]; let mut b = [0.0; 4]; for i in 0..4 { a[i][i] += 1.5; b[i] += 2.0; } let Some(r) = solve(a, b) else { return }; println!("{:?} {:?}", r, t);
 let mut n = 0usize; let up = |k: usize| { let Some(m) = Some(k).filter(|x| *x > 1) else { return false }; n += m; true }; let mut up = up; println!("{} {}", up(1), up(4)); println!("{}", n); }
