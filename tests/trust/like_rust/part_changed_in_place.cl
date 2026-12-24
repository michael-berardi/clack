fn set(a: &mut [i32], x: i32) { a[0] = x; }
fn main() {
    let mut v = vec![1, 2, 3, 4, 5];
    let a = &mut v[1..3]; a[0] = 20; set(a, 21); println!("{:?}", a); println!("{:?}", v);
}
