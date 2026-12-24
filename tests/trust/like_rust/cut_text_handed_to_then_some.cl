fn rest<'a>(title: &'a str) -> Option<&'a str> { let rest = title.trim_start_matches(|c: char| c.is_ascii_digit()); (rest.len() > 3).then_some(rest) }
fn main() { let title = format!("{}{}", 12, " a text long enough for the heap"); println!("{:?}", rest(&title)); }
