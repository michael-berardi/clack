fn none(v: &[i32]) -> Result<(), String> {
    let some = v.iter().filter(|x| **x > 1);
    some.count().eq(&0).then_some(()).ok_or_else(|| "some".to_string())
}
fn main() {
    println!("{:?} {:?}", none(&[1, 0]), none(&[1, 2]));
    let a = 3usize; let c = 'x'; let b = true;
    println!("{} {} {} {}", a.eq(&3), a.ne(&3), c.eq(&'x'), b.ne(&false));
    println!("{} {} {}", a.lt(&4), a.ge(&4), 1.5f64.eq(&1.5));
    println!("{:?} {:?}", a.cmp(&2), 1.5f64.partial_cmp(&2.5));
}
