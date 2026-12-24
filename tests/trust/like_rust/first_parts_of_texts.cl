fn last(name: &str) -> Option<String> { let name = name.to_string(); let name = name.rsplit('/').next()?.split('@').next()?; let (name, variant) = name.split_once(':').unwrap_or((name, "")); Some(format!("{} {}", name, variant)) }
fn first(query: &str) -> Option<usize> { let part = query.split('&').find(|p| p.starts_with("v="))?; let c = &part[2..]; Some(c.split('#').next().unwrap_or(c).len()) }
fn longest(s: &str) -> Option<&str> { s.split(' ').max_by_key(|w| w.len()) }
fn cut(s: &str) -> Option<&str> { let a = s.split(';').nth(1)?; let b = a.split(',').min()?; b.split('=').last() }
fn main() {
    println!("{:?} {:?} {:?} {:?}", last("a/b:x@c"), first("a=1&v=ab#c"), longest("a bcd ef"), cut("x;k=2,b=1"));
    let words = vec!["one".to_string(), "three".to_string()]; let w = words.iter().max_by_key(|w| w.len()).unwrap(); let c = w.chars().rev().next(); println!("{w} {:?}", c);
    let big = words.iter().map(|w| w.len()).max(); println!("{:?} {:?}", big, words.iter().find(|w| w.len() > 9).map(|w| w.split('e').next()));
}
