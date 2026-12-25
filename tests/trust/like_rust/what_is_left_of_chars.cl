// `c.as_str()` of characters that were gone through in part is a part of the text they came from.
fn f1(o: &str) -> &str { let mut i = o.chars(); i.next(); i.next_back(); let t = i.as_str(); t }
fn f2(o: &str) -> Option<&str> { let mut i = o.chars(); i.next(); i.next_back(); let t = i.as_str(); let u = &t; Some(*u) }
fn f3(o: &str) -> Vec<&str> { let mut v = Vec::new(); let mut c = o.chars(); loop { v.push(c.as_str()); if c.next().is_none() { break; } } v.truncate(3); v }
fn f4(o: &str) -> Option<&str> { let mut c = o.chars(); match c.next() { Some('1') => { let r = c.as_str(); let k = &r; Some(*k) } _ => None } }
fn f5(o: &str) -> Option<&str> { let mut c = o.chars(); let d = c.clone(); c.next(); let r = d.as_str(); let k = &r; Some(*k) }
fn f6(o: &str) -> &str { let mut c = o.chars(); while let Some(x) = c.next() { if x == ' ' { break; } } let r = c.as_str(); let k = &r; *k }
fn f7(o: &str) -> &str { let mut c = o.chars(); c.by_ref().take_while(|x| *x != ' ').count(); let r = c.as_str(); let k = &r; *k }
fn f8(o: &str) -> &str { let r = o.chars().as_str(); let k = &r; *k }
fn f9(o: &str) -> &str { let mut c = o[1..].chars(); c.next(); let r = c.as_str(); let k = &r; *k }
fn f10(o: &str) -> &str { let mut c = o.trim().chars(); c.next(); let r = c.as_str(); let k = &r; *k }
fn f11(o: &str) -> &str { let mut c = "zz".chars(); c.next(); if o.len() > 3 { c = o.chars(); c.next(); } let r = c.as_str(); let k = &r; *k }
fn f12(o: &str) -> &str { let mut c = o.chars(); c.next(); let c = c.as_str(); let mut c = c.chars(); c.next(); let r = c.as_str(); let k = &r; *k }
struct S13 { n: String } fn f13(o: &str) -> String { let s = S13 { n: o.to_string() }; let mut c = s.n.chars(); c.next(); let r = c.as_str(); let k = &r; k.to_string() }
fn f14(o: &str) -> &str { let mut c = o.chars(); let mut left = ""; while let Some(x) = c.next_back() { if x == 'l' { left = c.as_str(); } } let k = &left; *k }
fn f15(o: &str) -> Vec<&str> { let mut v = vec![]; for w in o.split(' ') { let mut c = w.chars(); if let Some(_) = c.next() { v.push(c.as_str()); } } v }
fn f16(o: &str) -> (char, &str) { let mut c = o.chars(); (c.next().unwrap(), c.as_str()) }
fn cap17(s: &str) -> String { let mut c = s.chars(); match c.next() { None => String::new(), Some(x) => x.to_uppercase().collect::<String>() + c.as_str() } } fn f17(o: &str) -> String { cap17(&o[3..]) }
fn f18(o: &str) -> &str { let g = |s: &str| { let mut c = s.chars(); c.next(); c.as_str().len() }; let n = g(o); &o[o.len() - n..] }
fn f19(o: &str) -> Vec<String> { o.split(' ').map(|w| { let mut c = w.chars(); match c.next() { Some(x) => format!("{}{}", x.to_uppercase(), c.as_str()), None => String::new() } }).collect() }
fn f20(o: &str) -> usize { let mut s = o.to_string(); let mut c = s.chars(); c.next(); let r = c.as_str().len(); s.push('x'); r + s.len() }
fn f21(o: &str) -> Option<&str> { let mut c = o.chars(); if c.next()? != '1' { return None; } if c.next_back() == Some('p') { return Some(c.as_str()); } Some(o) }
fn f22(o: &str) -> &str { let mut c = o.chars(); for _ in 0..3 { c.next(); } let r = if c.as_str().is_empty() { "none" } else { c.as_str() }; let k = &r; *k }
fn f23(o: &str) -> &str { let mut c = o.chars(); c.nth(2); let t = move || c.as_str(); let r = t(); let k = &r; *k }
fn first24(o: &str) -> Option<(char, &str)> { let mut c = o.chars(); c.next().map(|x| (x, c.as_str())) } fn f24(o: &str) -> Option<(char, &str)> { first24(o) }
fn main() {
    let t = format!("{}{}", 12, " é text long enough for the heap");
    println!("{:?}", f1(&t));
    println!("{:?}", f2(&t));
    println!("{:?}", f3(&t));
    println!("{:?}", f4(&t));
    println!("{:?}", f5(&t));
    println!("{:?}", f6(&t));
    println!("{:?}", f7(&t));
    println!("{:?}", f8(&t));
    println!("{:?}", f9(&t));
    println!("{:?}", f10(&t));
    println!("{:?}", f11(&t));
    println!("{:?}", f12(&t));
    println!("{:?}", f13(&t));
    println!("{:?}", f14(&t));
    println!("{:?}", f15(&t));
    println!("{:?}", f16(&t));
    println!("{:?}", f17(&t));
    println!("{:?}", f18(&t));
    println!("{:?}", f19(&t));
    println!("{:?}", f20(&t));
    println!("{:?}", f21(&t));
    println!("{:?}", f22(&t));
    println!("{:?}", f23(&t));
    println!("{:?}", f24(&t));
}
