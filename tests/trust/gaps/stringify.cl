macro_rules! s { ($e:expr) => { println!("{}", stringify!($e)) }; }
macro_rules! t { ($($t:tt)*) => { println!("{}", stringify!($($t)*)) }; }
macro_rules! i { ($i:ident, $t:ty, $l:literal) => { println!("{} {} {}", stringify!($i), stringify!($t), stringify!($l)) }; }
macro_rules! two { ($a:expr, $b:expr) => { println!("{}", stringify!($a + $b)) }; }
macro_rules! inner { ($e:expr) => { s!($e) }; }
fn main() { s!(1 + 2); s!((1 + 2) * 3); s!(a.b(c, 1)); s!(-1i16); s!(vec![1, 2]); s!(x); s!("a\n"); s!(b"q"); s!('x'); s!(&mut a[1..]); s!(!a && b); s!(|x| x + 1); s!(A { b: 1 }); s!((1)); s!(a as u32); s!(f::<u32>(1)); s!(*a); s!(if a { 1 } else { 2 });
 i!(foo, Vec<u8>, 5); i!(a, &'static str, "x"); inner!(1 + 1); two!(1, 2 * 3); println!("{}", stringify!(a + b)); println!("{}", stringify!(x.y(1), "z")); t!(a b c); t!(a.b); q::w(); }
#[test] fn n() {}
mod q { pub fn w() { macro_rules! r { ($($e:expr),*) => { $( println!("{} = {:?}", stringify!($e), $e); )* }; } let a = 3; r!(a * 2, "é\t", r"\d", b'x', r#"a"b"#, '\n', '\'', 0x10, 1_000u64, 1.50); assert_eq!(stringify!(a  +   b), "a + b"); } }
