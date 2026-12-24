// A boxed iterator in a loop, a list that is extended by what has a `next`, and ranges from the end.
struct Down { n: i32 } impl Iterator for Down { type Item = i32; fn next(&mut self) -> Option<i32> { if self.n == 0 { None } else { self.n -= 1; Some(self.n) } } } fn cols(r: i32) -> Box<dyn Iterator<Item = i32>> { if r % 2 == 0 { Box::new(0..3) } else { Box::new(Down { n: 3 }) } }
fn all(i: impl Iterator<Item = u32>) -> Vec<u32> { i.collect() } fn some<I: IntoIterator<Item = i64>>(i: I) -> i64 { let mut n = 0; for x in i { n = n * 10 + x; } n }
fn i1() { let mut c: Box<dyn Iterator<Item = i32>> = Box::new(Down { n: 3 }); println!("{:?}", c.next()); }
fn i2() { let c: Box<dyn Iterator<Item = i32>> = Box::new(Down { n: 3 }); for x in c { println!("{x}"); } }
fn i3() { let c: Box<dyn Iterator<Item = u32>> = Box::new(0..2); for x in c { println!("{x}"); } }
fn i4() { let c: Box<dyn Iterator<Item = u32>> = if true { Box::new(0..2) } else { Box::new((0..2).rev()) }; for x in c { println!("{x}"); } }
fn i5() { for x in cols(1) { println!("{x}"); } for x in cols(0) { println!("{x}"); } }
fn i6() { let v: Vec<i32> = cols(1).map(|x| x * 2).collect(); println!("{:?}", v); }
fn i7() { let mut v = vec![9]; v.extend(cols(1)); println!("{:?}", v); }
fn i8() { let mut v = vec![9]; v.extend(cols(1).map(|x| x + 1)); println!("{:?}", v); }
fn i9() { let mut v = vec![9]; v.extend(Down { n: 3 }); println!("{:?}", v); }
fn i10() { let mut v = vec![9]; v.extend(Down { n: 3 }.map(|x| x + 1)); println!("{:?}", v); }
fn i11() { let mut v = vec![9]; v.extend(Down { n: 3 }.filter(|x| *x > 0)); println!("{:?}", v); }
fn i12() { let mut v = vec![9.5]; v.extend(Down { n: 3 }.filter_map(|x| if x > 0 { Some(x as f64) } else { None })); println!("{:?}", v); }
fn i13() { let mut v = vec![9]; let d = Down { n: 3 }; v.extend(d.map(|x| x + 1)); println!("{:?}", v); }
fn i14() { println!("{}", cols(1).sum::<i32>() + cols(0).filter(|x| *x > 1).count() as i32); }
fn i15() { let mut it = cols(1).peekable(); println!("{:?} {:?}", it.peek().copied(), it.next()); }
fn i16() { let v: Vec<(usize, i32)> = cols(1).enumerate().collect(); println!("{:?}", v); }
fn i17() { let b = Box::new(vec![1, 2]); for x in b.iter() { println!("{x}"); } for x in *b { println!("{x}"); } }
fn i21() { let mut c: Box<dyn Iterator<Item = u32>> = Box::new((0..3).rev()); println!("{:?}", c.next()); }
fn i22() { let c: Box<dyn Iterator<Item = u32>> = Box::new((0..3).rev()); println!("{:?}", c.map(|x| x + 1).collect::<Vec<_>>()); }
fn i23() { let r = 1; let c: Box<dyn Iterator<Item = u32>> = if r == 0 { Box::new(0..3) } else { Box::new((0..3).rev()) }; println!("{:?}", c.collect::<Vec<_>>()); }
fn i24() { let c: Box<dyn Iterator<Item = u32>> = Box::new((0..3).rev().skip(1)); println!("{:?}", c.collect::<Vec<_>>()); }
fn i26() { let v = vec![1, 2, 3]; let c: Box<dyn Iterator<Item = i32>> = Box::new(v.into_iter().rev()); println!("{:?}", c.collect::<Vec<_>>()); }
fn i27() { let c: Box<dyn Iterator<Item = u32>> = Box::new((0..=6).step_by(2)); println!("{:?}", c.collect::<Vec<_>>()); }
fn i31() { println!("{:?} {:?}", all((0..3).rev()), all((0..=3).rev())); }
fn i32() { println!("{} {}", some((1..4).rev()), some(1..=4)); }
fn i33() { println!("{:?}", all((0..3).rev().rev())); }
fn i34() { println!("{:?}", all((0..9).rev().step_by(3))); }
fn i35() { println!("{:?}", all((3..3).rev())); }
fn i36() { let (a, b) = (1u32, 5); println!("{:?}", all((a..b).rev().map(|x| x * 2))); }
fn main() { i1(); i2(); i3(); i4(); i5(); i6(); i7(); i8(); i9(); i10(); i11(); i12(); i13(); i14(); i15(); i16(); i17(); i21(); i22(); i23(); i24(); i26(); i27(); i31(); i32(); i33(); i34(); i35(); i36(); }
