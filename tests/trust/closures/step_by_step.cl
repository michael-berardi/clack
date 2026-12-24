#[derive(Debug, Clone, PartialEq)]
enum Tok { Num(i64), Word(String), Op(char) }
fn lex(s: &str) -> Vec<Tok> {
    let mut out = Vec::new();
    let mut it = s.chars().peekable();
    while let Some(c) = it.next() {
        if c == ' ' { continue; }
        if c >= '0' && c <= '9' {
            let mut n = (c as i64) - 48;
            while let Some(d) = it.next_if(|d| *d >= '0' && *d <= '9') { n = n * 10 + (d as i64) - 48; }
            out.push(Tok::Num(n));
        } else if c >= 'a' && c <= 'z' {
            let mut w = String::new(); w.push(c);
            while it.peek().is_some_and(|d| *d >= 'a' && *d <= 'z') { w.push(it.next().unwrap()); }
            out.push(Tok::Word(w));
        } else { out.push(Tok::Op(c)); }
    }
    out
}
fn args(v: Vec<String>) -> Result<(String, Vec<String>, bool), String> {
    let mut name = String::new(); let mut rest = Vec::new(); let mut loud = false;
    let mut it = v.into_iter();
    while let Some(a) = it.next() {
        match a.as_str() {
            "--name" => name = it.next().ok_or_else(|| "no name".to_string())?,
            "--loud" => loud = true,
            "--" => { for x in it { rest.push(x); } break; }
            _ => return Err(format!("what is {a}")),
        }
    }
    Ok((name, rest, loud))
}
fn main() {
    println!("{:?}", lex("12 + ab*3"));
    println!("{:?}", args(vec!["--name".to_string(), "x".to_string(), "--".to_string(), "p".to_string(), "q".to_string()]));
    println!("{:?} {:?}", args(vec!["--name".to_string()]), args(vec!["z".to_string()]));
    let v = vec![1i64, 2, 3, 4, 5, 6];
    let mut it = v.iter();
    println!("{:?} {:?}", it.next(), it.find(|n| **n > 3));
    println!("{:?} {:?}", it.next_back(), it.len());
    println!("{:?}", it.map(|n| n * 2).collect::<Vec<i64>>());
    let mut it = v.iter().map(|n| n * 10);
    println!("{}", it.any(|n| n == 20)); println!("{:?}", it.next());
    println!("{:?}", it.by_ref().take(1).collect::<Vec<_>>()); println!("{:?}", it.nth(1)); println!("{:?}", it.next());
    let mut lines = "a: 1\nb: 2\n\nbody\nmore".lines();
    let mut heads = Vec::new();
    for l in lines.by_ref() { if l.is_empty() { break; } heads.push(l.to_string()); }
    println!("{:?} {}", heads, lines.collect::<Vec<_>>().join("|"));
    let mut a = vec![1, 3].into_iter().peekable(); let mut b = vec![2, 4].into_iter().peekable(); let mut all = Vec::new();
    loop {
        let left = match (a.peek().copied(), b.peek().copied()) { (x, y) => x.is_some_and(|x| y.is_none_or(|y| x < y)) };
        if left { all.push(a.next().unwrap()); } else if let Some(y) = b.next() { all.push(y); } else { break; }
    }
    println!("{:?}", all);
    let mut parts = "k=v=w".splitn(2, |c| c == '=');
    if let (Some(k), Some(x)) = (parts.next(), parts.next()) { println!("{k} {x}"); }
    let mut n = 0; let evens: Vec<i64> = std::iter::from_fn(|| { n += 2; if n > 8 { None } else { Some(n) } }).collect(); println!("{:?}", evens);
    println!("{:?}", std::iter::repeat("-").take(4).collect::<String>());
    let o = Some(3); for x in o { println!("{x}"); } for x in o.iter() { println!("{x}"); }
    let r: Result<(), String> = v.iter().map(|n| if *n > 4 { Err(format!("no {n}")) } else { Ok(()) }).collect(); println!("{:?}", r);
    println!("{:?}", v.iter().map(|n| if *n % 2 == 0 { Some(*n) } else { None }).flatten().sum::<i64>());
}
