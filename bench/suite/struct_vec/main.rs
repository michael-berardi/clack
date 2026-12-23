struct P { a: i64, b: i64, c: i64 }

fn main() {
    let n: usize = 10000000;
    let mut total: i64 = 0;
    for _ in 0..3 {
        let mut v: Vec<P> = Vec::new();
        for i in 0..n {
            v.push(P { a: i as i64, b: (i as i64) * 2, c: (i % 7) as i64 });
        }
        for i in 0..n {
            v[i].b = v[i].a + v[i].c;
            v[i].c += 1;
        }
        for i in 0..n {
            total += v[i].a + v[i].b + v[i].c;
        }
    }
    println!("total={}", total);
}
