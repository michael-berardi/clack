struct P { x: i64, y: i64 } struct S { a: Vec<i64>, p: P, n: i64 } impl S { async fn go(&mut self, o: &mut S) -> i64 { let (a, b, c) = tokio::join!(async { self.a.push(1); self.a.len() as i64 }, async { self.p.x += 3; self.n + self.p.y }, async { o.n += 1; o.p.x += 1; o.n + o.p.x }); a + b + c } }
async fn both(n: &mut Vec<i64>, t: &str) -> usize { n.push(1); n.len() + t.len() }
#[tokio::main]
async fn main() {
    let mut s = S { a: vec![], p: P { x: 1, y: 2 }, n: 4 }; let mut o = S { a: vec![], p: P { x: 1, y: 2 }, n: 4 };
    println!("{} {} {}", s.go(&mut o).await, s.p.x, o.n);
    let x = &mut s.a;
    let (a, b) = tokio::join!(async { x.push(1); x.len() }, async { s.p.x += 1; s.n });
    println!("{} {} {}", a, b, s.a.len());
    let (mut n, mut m) = (vec![1], vec![1]); let t = "ab".to_string(); let r = &t;
    let (a, b, c) = tokio::join!(both(&mut n, r), both(&mut m, r), async { r.len() });
    println!("{} {} {} {}", a, b, c, n.len());
}
