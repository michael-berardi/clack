fn quick(v: &mut [i32]) { if v.len() < 2 { return; } let p = v[v.len() - 1]; let mut k = 0; for i in 0..v.len() - 1 { if v[i] < p { v.swap(i, k); k += 1; } } let n = v.len() - 1; v.swap(k, n); let (a, b) = v.split_at_mut(k); quick(a); quick(&mut b[1..]); }
fn main() {
    let mut v = vec![1, 2, 3, 4, 5];
    let (a, b) = v.split_at_mut(2); a[0] = b[0]; b[2] += a[1]; std::mem::swap(&mut a[1], &mut b[1]); println!("{:?} {:?}", a, b);
    println!("{:?}", v);
    v[1..].iter_mut().for_each(|x| *x += 1); println!("{:?}", v);
    for (x, y) in v[1..].iter_mut().zip([5, 6]) { *x = y; } println!("{:?}", v);
    let n = v[2..].iter_mut().map(|x| { *x += 1; *x }).sum::<i32>(); println!("{} {:?}", n, v);
    let mut names = vec!["b".to_string(), "a".to_string(), "c".to_string()];
    { let part = &mut names[..2]; part.sort(); part[0].push('!'); part[1] = "z".to_string(); } println!("{:?}", names);
    for c in names.chunks_mut(2) { c[0] = format!("<{}>", c[0]); } println!("{:?}", names);
    let mut q = vec![3, 9, 1, 7, 2, 8]; quick(&mut q); println!("{:?}", q);
    let part = &mut q[1..5]; part.rotate_left(1); part[1..3].fill(0); println!("{:?}", q);
}
