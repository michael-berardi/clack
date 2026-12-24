// CL3003
fn f<const N: usize>(a: [i64; N]) -> usize { N } fn main() { println!("{}", f::<3>([1, 2])); }
