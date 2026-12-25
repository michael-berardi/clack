fn ranges(name: &str, f: impl Fn(char) -> bool) {
    let mut v: Vec<(u32, u32)> = Vec::new();
    for n in 0x80..=0x10FFFFu32 { if let Some(c) = char::from_u32(n) { if f(c) { match v.last_mut() { Some(l) if l.1 + 1 == n => l.1 = n, _ => v.push((n, n)) } } } }
    println!("/* {} ranges */\nstatic const uint32_t {}[][2] = {{", v.len(), name);
    for c in v.chunks(8) { println!("    {}", c.iter().map(|(a, b)| format!("{{0x{:x},0x{:x}}},", a, b)).collect::<String>()); }
    println!("}};");
}
fn cases(name: &str, f: impl Fn(char) -> Vec<char>) {
    // runs of code points moved by the same amount, one apart or two apart
    let mut v: Vec<(u32, u32, i32, u32)> = Vec::new(); let mut odd: Vec<(u32, Vec<char>)> = Vec::new();
    for n in 0x80..=0x10FFFFu32 { if let Some(c) = char::from_u32(n) { let t = f(c); if t == vec![c] { continue; } if t.len() != 1 { odd.push((n, t)); continue; }
        let d = t[0] as i64 as i32 - n as i32;
        if let Some(l) = v.last_mut() { if l.2 == d { let s = n - l.1; if (l.0 == l.1 && s <= 2) || (l.0 != l.1 && s == l.3) { l.1 = n; l.3 = s; continue; } } }
        v.push((n, n, d, 1)); } }
    println!("/* {} runs */\nstatic const struct {{ uint32_t from, to; int32_t by; uint32_t step; }} {}[] = {{", v.len(), name);
    for c in v.chunks(5) { println!("    {}", c.iter().map(|x| format!("{{0x{:x},0x{:x},{},{}}},", x.0, x.1, x.2, x.3)).collect::<String>()); }
    println!("}};");
    println!("static const uint32_t {}_long[][4] = {{", name);
    for c in odd.chunks(5) { println!("    {}", c.iter().map(|(n, t)| format!("{{0x{:x},0x{:x},0x{:x},0x{:x}}},", n, t[0] as u32, t.get(1).map_or(0, |c| *c as u32), t.get(2).map_or(0, |c| *c as u32))).collect::<String>()); }
    println!("}};");
}
fn main() {
    println!("/* What `char` says of characters above ASCII, as in Rust {} (Unicode {:?}). Made by tests/trust/std_rust/gen_unicode.rs. */", "1.97", char::UNICODE_VERSION);
    ranges("uni_alphabetic", |c| c.is_alphabetic()); ranges("uni_numeric", |c| c.is_numeric());
    ranges("uni_upper", |c| c.is_uppercase()); ranges("uni_lower", |c| c.is_lowercase()); ranges("uni_space", |c| c.is_whitespace());
    cases("uni_to_lower", |c| c.to_lowercase().collect()); cases("uni_to_upper", |c| c.to_uppercase().collect());
    ranges("uni_cased", |c| format!("{}Σ", c).to_lowercase().ends_with('ς'));
    ranges("uni_case_ignorable", |c| !format!("{}Σ", c).to_lowercase().ends_with('ς') && format!("a{}Σ", c).to_lowercase().ends_with('ς'));
}
