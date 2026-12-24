struct Held<'a> { of: &'a str }
fn keep(s: &str) -> usize { let h = Held { of: s }; h.of.len() }
fn longest(source: &str) -> String {
    let mut best = source; let mut n = keep(&source[..1]);
    for part in source.split(' ') { let mut cut = part; while let Some(rest) = cut.strip_prefix('-') { cut = rest; } if keep(cut) >= n { n = cut.len(); best = cut; } }
    let mut other = best; other = other.trim_matches('x'); if n > 3 { other = &other[1..]; }
    format!("{best}|{other}|{n}")
}
fn main() { for i in 0..3 { println!("{}", longest(&format!("--a{i} bb ---xcccc{i}x d"))); } }
