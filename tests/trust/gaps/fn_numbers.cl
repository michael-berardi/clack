fn apply<T, R>(x: T, f: impl Fn(T) -> R) -> R { f(x) }
fn ap2<T, R, F: Fn(T) -> R>(f: F, x: T) -> R { f(x) }
fn both<T: Copy, R>(a: T, f: fn(T) -> R) -> R { f(a) }
fn main() { println!("{}", apply(4, |x| x * 10)); println!("{}", ap2(|x| x * 10, 5)); println!("{}", both(6, |x| x * 10)); println!("{}", apply(1.5, |x| x * 2.0)); println!("{}", ap2(|x| x * 10, 5u8)); }
