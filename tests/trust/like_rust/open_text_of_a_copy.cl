struct Held<'a> { of: &'a str }
fn validate(s: &str) -> Result<(), String> { let h = Held { of: s }; if h.of == "bad" { Err(format!("{}!", h.of)) } else { Ok(()) } }
fn all(source: &str) -> Result<usize, String> {
    let mut n = 0;
    for line in source.lines().filter(|l| !l.starts_with('#')) {
        for quote in ['"', '\''] {
            let mut rest = line;
            while let Some(start) = rest.find(quote) {
                let after = &rest[start + quote.len_utf8()..];
                let Some(end) = after.find(quote) else { break };
                validate(&after[..end])?;
                rest = &after[end + quote.len_utf8()..];
                n += 1;
            }
        }
    }
    Ok(n)
}
fn main() { for s in ["bad", "ok"] { println!("{:?}", all(&format!("# \"bad\"\na \"b\" 'c' \"{s}\" \"d\nx"))); } }
