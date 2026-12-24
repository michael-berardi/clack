// What ends one part of a chain (take, take_while, map_while, scan, zip) does not end what `chain` adds after it.
fn part1() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<i64> = v.iter().copied().take(2).chain([7, 8]).collect(); println!("{:?}", x); }
fn part2() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<i64> = v.iter().copied().take(2).chain(w.iter().copied()).collect(); println!("{:?}", x); }
fn part3() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<&i64> = v.iter().take(2).chain(w.iter()).collect(); println!("{:?}", x); }
fn part4() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<&i64> = v.iter().take(2).chain(w.iter().take(1)).chain(v.iter().skip(4)).collect(); println!("{:?}", x); }
fn part5() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<&i64> = v.iter().take_while(|x| **x < 3).chain(w.iter()).collect(); println!("{:?}", x); }
fn part6() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<&i64> = v.iter().skip(3).chain(w.iter()).collect(); println!("{:?}", x); }
fn part7() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: i64 = v.iter().take(2).chain(w.iter()).sum(); println!("{:?}", x); }
fn part8() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; for y in v.iter().take(2).chain(w.iter()) { println!("{}", y); } }
fn part9() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<(usize, &i64)> = v.iter().take(2).chain(w.iter()).enumerate().collect(); println!("{:?}", x); }
fn part10() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<i64> = v.iter().map_while(|x| if *x < 3 { Some(x * 2) } else { None }).chain(w.iter().map(|x| x * 3)).collect(); println!("{:?}", x); }
fn part11() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<i64> = v.iter().filter(|x| **x > 3).chain(w.iter()).cloned().collect(); println!("{:?}", x); }
fn part12() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<&i64> = v.iter().skip_while(|x| **x < 3).chain(w.iter()).collect(); println!("{:?}", x); }
fn part13() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<&i64> = v.iter().chain(w.iter()).take(6).chain(w.iter()).collect(); println!("{:?}", x); }
fn part14() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<&i64> = v.iter().step_by(2).chain(w.iter()).step_by(2).collect(); println!("{:?}", x); }
fn part15() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x = v.iter().take(2).chain(w.iter()).any(|x| *x == 8); println!("{:?}", x); }
fn part16() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<&i64> = v.iter().take(3).rev().chain(w.iter().rev()).collect(); println!("{:?}", x); }
fn part17() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<(&i64, &i64)> = v.iter().take(1).chain(w.iter()).zip(v.iter()).collect(); println!("{:?}", x); }
fn part18() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x = v.iter().take(1).chain(w.iter()).last(); println!("{:?}", x); let y = v.iter().take(1).chain(&w).count(); println!("{:?}", y); }
fn part19() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let mut n = 0; let x: Vec<i64> = v.iter().scan(0, |s, x| { *s += x; if *s > 5 { None } else { Some(*s) } }).chain(w.iter().map(|x| { n += 1; x * n })).collect(); println!("{:?}", x); }
fn part20() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<i64> = v.iter().take(2).flat_map(|a| w.iter().take(1).chain(v.iter().take(2)).map(move |b| a * b)).chain(w.iter().copied()).collect(); println!("{:?}", x); }
fn part21() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x = v.iter().take(2).chain(w.iter().take(1)).chain(v.iter()).find(|x| { println!("s{}", x); **x == 7 }); println!("{:?}", x); }
fn part22() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; 'o: for a in 0..3 { for y in v.iter().take(2).chain(w.iter().take(1)).chain(v.iter().skip(3)) { if *y == 7 { continue 'o; } if a == 2 { break 'o; } println!("{} {}", a, y); } } }
fn part23() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; for y in v.iter().take(2).chain(w.iter().take(1)).chain(v.iter().skip(3)) { if *y == 2 { continue; } if *y == 5 { break; } println!("{}", y); } }
fn part24() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<i64> = v.iter().take(3).chain(w.iter().chain(v.iter().take(1)).take(2)).take(4).chain(w.iter()).copied().collect(); println!("{:?}", x); }
fn part25() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let mut it = v.iter().take(2).chain(w.iter()); println!("{:?} {:?} {:?}", it.next(), it.next(), it.next()); println!("{:?}", it.collect::<Vec<_>>()); }
fn part26() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Result<Vec<i64>, String> = v.iter().take(2).chain(w.iter()).map(|x| if *x == 8 { Err(format!("e{}", x)) } else { Ok(*x) }).collect(); println!("{:?}", x); }
fn part27() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<(i64, char)> = v.iter().copied().zip("ab".chars()).chain(w.iter().copied().zip("cdef".chars())).collect(); println!("{:?}", x); }
fn part28() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x = v.iter().take(2).chain(w.iter()).rev().take(3).collect::<Vec<_>>(); println!("{:?}", x); }
fn part29() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x = v.iter().take(2).chain(w.iter()).nth(2); println!("{:?} {:?}", x, v.iter().take(2).chain(w.iter()).max()); }
fn part30() { let v = vec![1i64, 2, 3, 4, 5]; let w = vec![7i64, 8]; let x: Vec<i64> = (1..).take(3).chain(10..12).chain((20..).step_by(5).take(2)).collect(); println!("{:?}", x); }
fn main() { part1(); part2(); part3(); part4(); part5(); part6(); part7(); part8(); part9(); part10(); part11(); part12(); part13(); part14(); part15(); part16(); part17(); part18(); part19(); part20(); part21(); part22(); part23(); part24(); part25(); part26(); part27(); part28(); part29(); part30(); }
