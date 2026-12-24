fn f<'a>(v: &'a [i32], o: &mut Vec<&'a [i32]>, h: &mut Option<&'a [i32]>) { o.push(v); *h = Some(v); for i in 0..2 { o.push(&v[i..]); let c = v; o.push(c); } }
struct K<'a> { v: &'a [i32], w: (&'a [i32], usize) }
fn k<'a>(v: &'a [i32]) -> K<'a> { K { v, w: (v, 1) } }
fn main() { let a = vec![1, 2, 3]; let mut o = vec![]; let mut h = None; f(&a, &mut o, &mut h); f(&a[1..], &mut o, &mut h); println!("{:?} {:?}", o, h); let x: Vec<K> = (0..3).map(|i| k(&a[i..])).collect(); for y in &x { println!("{:?} {:?}", y.v, y.w); } }
