struct N(i32); impl Drop for N { fn drop(&mut self) { println!("end {}", self.0); } }
fn made(n: i32) -> Vec<N> { (0..n).map(N).collect() }
fn main() {
    for x in &made(3) { if x.0 == 1 { continue; } println!("{}", x.0); }
    for x in made(3) { if x.0 == 1 { continue; } println!("{}", x.0); }
    for x in &made(3) { if x.0 == 1 { break; } println!("{}", x.0); }
    'a: for x in made(2) { for y in &made(2) { if y.0 == 1 { continue 'a; } println!("{} {}", x.0, y.0); } }
    let mut n = 0; 'b: loop { for x in made(2).iter() { n += x.0; if n > 2 { break 'b; } if x.0 == 0 { continue; } } }
    println!("{n}");
    let r = loop { let l = made(1); if l.len() == 1 { break l; } }; println!("{}", r.len());
}
