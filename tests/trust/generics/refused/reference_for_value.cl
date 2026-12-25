// CL3003
fn f<T: Clone>(t: &T) -> T { t } fn main() { println!("{}", f(&1)); }
