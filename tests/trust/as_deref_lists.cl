// `as_deref` of a list that may be there gives a part of a list, `&[T]`. What it was made into for a `&Vec<T>` was gone when it was looked at (release builds).
fn pick(o: Option<&[u8]>, own: &Option<Vec<u8>>, k: i64) -> usize {
    let e = own.as_deref().or(o).unwrap();
    let f = o.or(own.as_deref()).unwrap();
    let mut best = own.as_deref().unwrap_or(&[]);
    if k > 1 { best = o.unwrap(); }
    let g = match own.as_deref() { Some(x) => x, None => o.unwrap() };
    let h = if k > 0 { own.as_deref() } else { o };
    let r: Result<&[u8], String> = own.as_deref().ok_or("none".to_string()).or_else(|_| o.ok_or("no".to_string()));
    let mut l = vec![e, f];
    l.push(best); l.push(g); l.push(h.unwrap_or(b"zz")); l.push(r.unwrap());
    if let Some(x) = own.as_deref().or(o) { l.push(x); }
    let t = (own.as_deref().or(o), 5);
    l.push(t.0.unwrap());
    noise(k);
    for x in &l { print!("{:?} ", x); }
    println!("");
    l.len()
}
fn noise(k: i64) -> i64 { let mut a = [0i64; 64]; let mut i = 0; while i < 64 { a[i] = k * 7777 + i as i64; i += 1; } let mut s = 0; for x in a.iter() { s ^= *x; } if s == 123 { println!("{}", s); } s }
fn pick_again(o: Option<&[u8]>, own: &Option<Vec<u8>>, k: i64) {
    let e = own.as_deref().or(o).unwrap();
    let f = o.or(own.as_deref()).unwrap();
    noise(k);
    let g = match own.as_deref() { Some(x) => x, None => o.unwrap() };
    noise(k + 1);
    println!("{:?} {:?} {:?}", e, f, g);
    let mut n = 0;
    for i in 0..3 { let q = own.as_deref().or(o); noise(i); if let Some(x) = q { n += x.len(); } }
    let t = (own.as_deref().or(o), 5);
    noise(k);
    println!("{} {:?} {}", n, t.0.unwrap(), t.1);
}
fn main() {
    let a = vec![1u8, 2, 3];
    pick(Some(&a), &None, 0);
    pick(Some(&a), &None, 1);
    pick(Some(&a), &Some(vec![7, 8]), 2);
    pick(Some(&a[1..]), &Some(vec![7, 8]), 0);
    pick_again(Some(&a), &None, 0);
    pick_again(Some(&a), &Some(vec![7, 8]), 2);
    pick_again(Some(&a[1..]), &Some(vec![7, 8]), 0);
    pick_again(None, &Some(vec![7, 8]), 0);
}
