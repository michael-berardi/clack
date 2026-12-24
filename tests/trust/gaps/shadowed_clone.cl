fn main() {
    let x = vec![1, 2];
    let x = x.clone();
    let it = x.iter();
    let it = it.clone();
    let mut it = it.clone();
    println!("{:?} {:?}", it.next(), it.last());
    println!("{x:?}");
}
