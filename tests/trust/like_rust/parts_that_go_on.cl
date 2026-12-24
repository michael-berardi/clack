// A part of a text goes on as that part, through names, blocks, closures, loops and early returns: it is not cut from a copy that ends too early.
fn x1(raw: &str) -> &str { let v = &raw[1..]; let w = v.trim_matches(|c| c == '"'); w }
fn x2(raw: &str) -> &str { let v = raw.trim(); let w = { let s = &v; &s[1..] }; w }
fn x3(raw: &str) -> &str { let v = raw.trim(); let w = 'a: { let s = &v; if s.len() > 90 { break 'a &s[0..0]; } &s[1..] }; w }
fn x4(raw: &str) -> &str { let v = raw.trim(); let w = { let s = v; &s[1..] }; w }
fn x5(raw: &str) -> &str { let v = raw.trim(); let s = &v; let w = &s[1..]; w }
fn x6(raw: &str) -> &str { let v = raw.trim(); let w = v.trim_start_matches(|c| c == '"'); w }
fn x7(raw: &str) -> &str { let v = raw.trim(); let w = { let s = &v; s.trim() }; w }
fn x8(raw: &str) -> &str { let v = raw.split('=').next().unwrap(); let w = v.trim_start_matches(|c| c == '"'); w }
fn x9(raw: &str) -> &str { let v = raw.split('=').nth(0).unwrap(); let v = v.trim_matches(|c| c == '"'); let v = v.trim_end_matches(|c| c == 'h'); v }
fn x10(raw: &str) -> &str { let l: Vec<&str> = raw.split('=').collect(); let v = l[0]; let w = v.trim_matches(|c| c == '"'); w }
fn x11(raw: &str) -> &str { let l: Vec<&str> = raw.split('=').collect(); let w = l[0].trim_matches(|c| c == '"'); w }
fn x12(raw: &str) -> &str { for v in raw.split('=') { let w = v.trim_matches(|c| c == '"'); return w; } raw }
fn x13(raw: &str) -> &str { let Some((v, _)) = raw.split_once('h') else { return raw }; let w = v.trim_matches(|c| c == '"'); w }
fn x14(raw: &str) -> &str { let v = raw.strip_prefix('"').unwrap_or(raw); v.strip_suffix(|c| c == '"').unwrap_or(v) }
fn x15(raw: &str) -> &str { let v = raw.strip_prefix(|c| c == '"').unwrap(); let w = v.strip_suffix(|c| c == '"').unwrap(); w }
fn x16(raw: &str) -> &str { let v = if raw.len() > 3 { raw.trim() } else { raw }; let w = v.trim_matches(|c| c == '"'); w }
fn x17(raw: &str) -> &str { let v = match raw.find('h') { Some(i) => &raw[..i], None => raw }; let w = v.trim_matches(|c| c == '"'); w }
fn x18(raw: &str) -> &str { let t = (raw.trim(), 1); let w = t.0.trim_matches(|c| c == '"'); w }
fn x19(raw: &str) -> &str { let t = Some(raw.trim()); let w = t.map(|v| v.trim_matches(|c| c == '"')).unwrap(); w }
struct P20<'a> { t: &'a str } fn x20(raw: &str) -> &str { let p = P20 { t: raw.trim() }; let w = p.t.trim_matches(|c| c == '"'); w }
fn x21(raw: &str) -> &str { let Some(v) = raw.find("zz") else { return raw }; &raw[v..] }
fn x22(raw: &str) -> &str { if raw.len() > 3 { return raw; } &raw[1..] }
fn x23(raw: &str) -> &str { let v = match raw.find("zz") { Some(v) => v, None => return raw }; &raw[v..] }
fn x24(raw: &str) -> &str { let raw = raw.trim(); if raw.len() > 3 { return raw; } &raw[1..] }
fn x25(mut raw: &str) -> &str { if raw.len() > 3 { raw = &raw[1..]; return raw; } raw }
fn x26(mut raw: &str) -> &str { while raw.len() > 10 { return raw; } raw = raw.trim(); raw }
fn x27(raw: &str) -> &str { let Some((v, _)) = raw.split_once('z') else { return raw }; v }
fn x28(raw: &str) -> &str { let w = 'a: { if raw.len() > 90 { break 'a &raw[0..0]; } &raw[1..] }; w }
fn x29(raw: &str) -> &str { let w = 'a: { if raw.len() > 3 { break 'a raw.trim(); } raw }; w }
fn x30(raw: &str) -> &str { let w = loop { break &raw[1..]; }; w }
fn x31(raw: &str) -> &str { loop { break &raw[1..]; } }
fn x32(raw: &str) -> &str { let w: &str = 'a: { if raw.len() > 90 { break 'a ""; } &raw[1..] }; w }
fn x33(raw: &str) -> &str { let v = raw.trim(); let w = loop { let s = v; if s.len() > 2 { break &s[1..]; } }; w }
fn x34(raw: &str) -> &str { let Some((v, _)) = raw.split_once('h') else { return raw }; v }
fn x35(raw: &str) -> &str { let Some((v, _)) = raw.split_once('h') else { return "" }; let w = v.trim_matches(|c| c == '"'); w }
fn x36(raw: &str) -> &str { let (v, _) = raw.split_once('h').unwrap(); let w = v.trim_matches(|c| c == '"'); w }
fn x37(raw: &str) -> &str { let (v, _) = raw.split_once('h').unwrap(); v }
fn x38(raw: &str) -> &str { let (v, _) = raw.split_once('h').unwrap(); v.trim_matches('"') }
fn x39(raw: &str) -> &str { if let Some((v, _)) = raw.split_once('h') { return v.trim_matches(|c| c == '"'); } raw }
fn x40(raw: &str) -> &str { match raw.split_once('h') { Some((v, _)) => v.trim_matches(|c| c == '"'), None => raw } }
fn x41(raw: &str) -> &str { match raw.rsplit_once(|c: char| c == 'h') { Some((v, _)) => v, None => raw } }
fn x42(raw: &str) -> &str { let v = raw.split_once('h').map(|p| p.0).unwrap_or(raw); v }
fn x43(raw: &str) -> &str { let v = raw.split_once(|c: char| c == 'h').map(|(a, _)| a).unwrap_or(raw); let v = v.trim_matches(|c| c == '"'); v }
fn x44(raw: &str) -> &str { let l = vec![raw]; let w = loop { if l.len() > 5 { break &raw[2..]; } break l[0]; }; w }
fn x45(raw: &str) -> &str { let l = vec![raw]; let w = loop { if l.len() > 5 { break l[0]; } break &raw[1..]; }; w }
fn x46(raw: &str) -> &str { let l: Vec<String> = vec![raw.to_string()]; let w = loop { if l.len() > 5 { break &l[0][..]; } let z = &l[0]; break &z[1..]; }; if w.len() > 2 { raw } else { "" } }
fn main() {
    let s = String::from("\"abcdefgh\"");
    println!("1 {}", x1(&s));
    println!("2 {}", x2(&s));
    println!("3 {}", x3(&s));
    println!("4 {}", x4(&s));
    println!("5 {}", x5(&s));
    println!("6 {}", x6(&s));
    println!("7 {}", x7(&s));
    println!("8 {}", x8(&s));
    println!("9 {}", x9(&s));
    println!("10 {}", x10(&s));
    println!("11 {}", x11(&s));
    println!("12 {}", x12(&s));
    println!("13 {}", x13(&s));
    println!("14 {}", x14(&s));
    println!("15 {}", x15(&s));
    println!("16 {}", x16(&s));
    println!("17 {}", x17(&s));
    println!("18 {}", x18(&s));
    println!("19 {}", x19(&s));
    println!("20 {}", x20(&s));
    println!("21 {}", x21(&s));
    println!("22 {}", x22(&s));
    println!("23 {}", x23(&s));
    println!("24 {}", x24(&s));
    println!("25 {}", x25(&s));
    println!("26 {}", x26(&s));
    println!("27 {}", x27(&s));
    println!("28 {}", x28(&s));
    println!("29 {}", x29(&s));
    println!("30 {}", x30(&s));
    println!("31 {}", x31(&s));
    println!("32 {}", x32(&s));
    println!("33 {}", x33(&s));
    println!("34 {}", x34(&s));
    println!("35 {}", x35(&s));
    println!("36 {}", x36(&s));
    println!("37 {}", x37(&s));
    println!("38 {}", x38(&s));
    println!("39 {}", x39(&s));
    println!("40 {}", x40(&s));
    println!("41 {}", x41(&s));
    println!("42 {}", x42(&s));
    println!("43 {}", x43(&s));
    println!("44 {}", x44(&s));
    println!("45 {}", x45(&s));
    println!("46 {}", x46(&s));
}
