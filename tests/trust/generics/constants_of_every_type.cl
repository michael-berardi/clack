fn b(n: i64) -> &'static bool { if n > 0 { &true } else { &false } }
fn c(n: i64) -> &'static char { if n > 0 { &'x' } else { &'é' } }
fn f(n: i64) -> &'static f64 { if n > 0 { &1.5 } else { &-2.25 } }
fn s(n: i64) -> &'static f32 { if n > 0 { &1.5f32 } else { &-0.1f32 } }
fn u(n: i64) -> &'static u64 { if n > 0 { &18446744073709551615 } else { &0x10 } }
fn i(n: i64) -> &'static i64 { if n > 0 { &-9223372036854775808 } else { &-1 } }
fn y(n: i64) -> &'static u8 { if n > 0 { &b'a' } else { &200u8 } }
fn h(n: i64) -> &'static i8 { if n > 0 { &-128 } else { &127 } }
fn z(n: i64) -> &'static usize { if n > 0 { &3usize } else { &0 } }
fn w(n: i64) -> &'static i32 { if n > 0 { &-2147483648 } else { &-5 } }
fn v(n: i64) -> &'static isize { if n > 0 { &-7 } else { &7 } }
fn noise(n: i64) -> i64 { let a = [n; 64]; let mut t = 0; for x in &a { t += *x; } t }
fn main() { for n in 0..2 { let q = (b(n), c(n), f(n), s(n), u(n), i(n), y(n), h(n), z(n)); println!("{} {} {}", noise(n), w(n), v(n)); println!("{} {} {} {} {} {} {} {} {}", q.0, q.1, q.2, q.3, q.4, q.5, q.6, q.7, q.8); } }
