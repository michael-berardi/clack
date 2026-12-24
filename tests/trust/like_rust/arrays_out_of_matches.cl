#[derive(Debug, Clone, Copy)] struct W { a: f64 }
const PRIOR: [f64; 4] = [1.0, 2.0, 3.0, 4.0];
fn f(n: i32) -> Result<[f64; 4], String> { match n { 0 => Ok([1.0; 4]), 1 => Err("LocalX".into()), _ => Err("bad".into()) } }
fn solve(a: [[f64; 4]; 4], b: [f64; 4]) -> Option<[f64; 4]> { if a[0][0] == 0.0 { None } else { Some([a[0][0], b[1], a[1][0], 1.0]) } }
fn vals(n: i32) -> Option<[String; 3]> { let v: Vec<String> = (0..n).map(|x| x.to_string()).collect(); v.try_into().ok() }
fn fit(n: i32) -> Result<f64, String> { let t = match f(n) { Ok(t) => t, Err(e) if e.starts_with("Local") => [0.0; 4], Err(e) => return Err(e), }; let mut s = 0.5; for (i, x) in t.iter().enumerate() { s += x * i as f64; } Ok(s) }
fn go(on: bool) -> (W, &'static str, Option<f64>) { let mut ata = [[0.0; 4]; 4]; let mut aty = [0.0; 4]; if on { for i in 0..4 { ata[i][i] += 1.5; aty[i] += 0.5 * PRIOR[i]; for j in 0..4 { ata[i][j] += 1.0; } } } let Some(r) = solve(ata, aty) else { return (W { a: 0.0 }, "prior", None); }; (W { a: r[0] + r[1] + r[2] }, "fit", Some(r[3])) }
fn main() { println!("{:?} {:?} {:?}", fit(0), fit(1), fit(2)); println!("{:?} {:?}", go(true), go(false)); for i in 2..4 { let Some(read) = vals(i) else { println!("none"); continue; }; let [a, b, c] = read; println!("{a} {b} {c}"); } }
