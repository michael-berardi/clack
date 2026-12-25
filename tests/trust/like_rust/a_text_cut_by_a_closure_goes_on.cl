struct P<'a> { t: &'a str }
impl<'a> P<'a> { fn cut(&self) -> &'a str { self.t.trim_matches(|c: char| c == '-') } fn opt(&self) -> Option<&'a str> { let u = self.t.strip_prefix(|c: char| c == '-')?; let w = u.trim_end_matches(|c: char| c == '-'); (!w.is_empty()).then_some(w) } }
fn first<'a>(t: &'a str) -> Vec<&'a str> { let a = t.strip_prefix("--").unwrap_or(t); let b = a.trim_end_matches(|c: char| !c.is_alphabetic()); let c = b.trim_start_matches(char::is_uppercase); vec![a, b, c] }
fn own(t: &str) -> String { let t = t.to_uppercase(); let u = t.trim_matches(|c: char| c == '-'); u.to_string() }
fn main() {
    let s = String::from("--Title of something quite long, more than the inline room--");
    let p = P { t: &s }; println!("{} | {:?}", p.cut(), p.opt()); println!("{:?} {}", first(&s), own(&s));
    let mut longest = ""; for w in s.split(' ') { let w = w.trim_matches(|c: char| !c.is_alphanumeric()); if w.len() > longest.len() { longest = w; } } println!("{longest}");
    let kept: Vec<&str> = s.split(' ').map(|w| w.trim_start_matches(|c: char| c == '-')).filter(|w| w.len() > 4).collect(); println!("{kept:?}");
    let e = s.strip_suffix(|c: char| c == '-').and_then(|x| x.strip_suffix(|c: char| c == '-')).map(|x| x.trim_start_matches(|c| c == '-')); println!("{e:?}");
}
