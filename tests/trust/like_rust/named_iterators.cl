// Iterators that have a name: taken on, cloned, looked at from either end; also with `Read` in sight, whose take() and by_ref() are others.
use std::io::Read;
fn part1() { let v = vec![1u8, 2, 3, 4, 5]; let it = v.iter(); let a: Vec<&u8> = it.take(2).collect(); println!("{:?}", a); }
fn part2() { let v = vec![1u8, 2, 3, 4, 5]; let it = v.iter().skip(1); let a: Vec<&u8> = it.take(2).collect(); println!("{:?}", a); }
fn part3() { let v = vec![1u8, 2, 3, 4, 5]; let it = v.iter(); let a: Vec<&u8> = it.collect(); println!("{:?}", a); }
fn part4() { let v = vec![1u8, 2, 3, 4, 5]; let it = v.iter(); let a: Vec<u8> = it.map(|x| x + 1).collect(); println!("{:?}", a); }
fn part5() { let v = vec![1u8, 2, 3, 4, 5]; let mut it = v.iter(); let a: Vec<&u8> = it.by_ref().collect(); println!("{:?}", a); }
fn part6() { let v = vec![1u8, 2, 3, 4, 5]; let mut it = v.iter(); it.next(); let a: Vec<&u8> = it.take(2).collect(); println!("{:?}", a); }
fn part7() { let v = vec![1u8, 2, 3, 4, 5]; let it = "hello".bytes(); let a: Vec<u8> = it.take(2).collect(); println!("{:?}", a); }
fn part8() { let v = vec![1u8, 2, 3, 4, 5]; let it = "hello".chars(); let a: String = it.rev().take(2).collect(); println!("{:?}", a); }
fn part9() { let v = vec![1u8, 2, 3, 4, 5]; let w: Vec<i64> = vec![1, 2]; let it = w.iter(); let a: Vec<&i64> = it.take(1).collect(); println!("{:?}", a); }
fn part10() { let v = vec![1u8, 2, 3, 4, 5]; let s: u32 = v.iter().take(3).map(|x| *x as u32).sum(); println!("{}", s); }
fn part11() { let v = vec![1u8, 2, 3, 4, 5]; let s: Vec<&u8> = v.iter().take(3).collect(); println!("{:?}", s); }
fn part12() { let v = vec![1u8, 2, 3, 4, 5]; let s: Vec<u8> = v.iter().copied().take(3).collect(); println!("{:?}", s); }
fn part13() { let v = vec![1u8, 2, 3, 4, 5]; let mut it = v.iter(); let a: Vec<&u8> = it.by_ref().collect(); println!("{:?}", a); }
fn part14() { let v = vec![1u8, 2, 3, 4, 5]; let mut it = v.iter(); let a: Vec<&u8> = it.take(2).collect(); println!("{:?}", a); }
fn part15() { let v = vec![1u8, 2, 3, 4, 5]; let mut b = "hello".bytes(); let x: Vec<u8> = b.by_ref().take(2).collect(); println!("{:?} {:?}", x, b.next()); }
fn part16() { let v = vec![1u8, 2, 3, 4, 5]; let t = "text here"; let mut o = String::new(); t.as_bytes().take(4).read_to_string(&mut o).unwrap(); println!("{}", o); }
fn part17() { let v = vec![1u8, 2, 3, 4, 5]; let s: &[u8] = &v; let x: Vec<u8> = s.iter().take(2).chain(s.iter().skip(3)).copied().collect(); println!("{:?}", x); }
fn part18() { let v = vec![1i64, 2, 3]; let mut w = v.iter().peekable(); w.next(); println!("{:?}", w.clone().last()); }
fn part19() { let v = vec![1i64, 2, 3]; let mut w = v.iter().peekable(); w.next(); let u = w.clone(); for a in u { println!("{}", a); } }
fn part20() { let v = vec![1i64, 2, 3]; let mut w = "x y z".split(' '); w.next(); println!("{:?}", w.clone().last()); }
fn part21() { let v = vec![1i64, 2, 3]; let mut w = "x y z".split(' '); w.next(); let u = w.clone(); for a in u { println!("{}", a); } }
fn part22() { let v = vec![1i64, 2, 3]; let mut w = v.iter().map(|x| x * 2); w.next(); println!("{:?}", w.clone().last()); println!("{:?}", w.last()); }
fn part23() { let v = vec![1i64, 2, 3]; let mut w = v.iter().map(|x| x * 2); w.next(); let u = w.clone(); for a in u { println!("{}", a); } }
fn part24() { let v = vec![1i64, 2, 3]; let mut w = v.iter().map(|x| x * 2); w.next(); let mut u = w.clone(); u.next(); for a in u { println!("{}", a); } for a in w { println!("{}", a); } }
fn part25() { let v = vec![1i64, 2, 3]; let mut w = "x y z".split(' '); w.next(); println!("{:?}", w.last()); }
fn part26() {
    let v = vec![1u8, 2, 3, 4, 5]; let it = v.iter(); let c = it.clone(); println!("{} {}", it.len(), c.count());
    let w = vec![String::from("a"), String::from("b")]; let it = w.into_iter(); let x: Vec<String> = it.take(1).collect(); println!("{:?}", x);
    let a = [1, 2, 3]; let it = a.iter(); for q in it { println!("{}", q); } let it = a.iter(); let s: i32 = it.skip(1).sum(); println!("{}", s);
    let s = "héy"; let it = s.chars(); let r: String = it.skip(1).collect(); println!("{}", r); let it = v.iter(); println!("{:?} {:?}", it.clone().max(), it.zip(a.iter()).last());
    let o = Some(3); let it = o.iter(); println!("{}", it.count());
}
fn part27() {
    let v = vec![3, 1, 2]; let it = v.iter().map(|x| x * 2); let c = it.clone(); println!("{:?} {:?} {}", it.clone().max(), it.clone().rev().collect::<Vec<_>>(), c.sum::<i32>()); println!("{:?}", it.collect::<Vec<_>>());
    let mut p = "abc".chars(); p.next(); let q = p.clone(); println!("{:?} {:?}", p.clone().next(), q.collect::<String>()); println!("{:?} {}", p.next(), p.clone().count());
    let mut w = "x y z".split(' ').peekable(); w.next(); println!("{:?} {:?}", w.clone().last(), w.peek()); let u = w.clone(); for a in u { println!("{}", a); } println!("{:?}", w.next());
}
fn main() { part1(); part2(); part3(); part4(); part5(); part6(); part7(); part8(); part9(); part10(); part11(); part12(); part13(); part14(); part15(); part16(); part17(); part18(); part19(); part20(); part21(); part22(); part23(); part24(); part25(); part26(); part27(); }
