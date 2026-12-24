// Parts cut out of a text of its own, whatever made that text.
fn a1(r: &str) -> usize { let w = vec![r]; let own = w.join(" "); let v = own.trim_matches(|c| c == '"'); v.len() }
fn a2(r: &str) -> usize { let own = r.to_uppercase(); let v = own.trim_matches(|c| c == '"'); v.len() }
fn a3(r: &str) -> usize { let own = r.replace('a', "b"); let v = own.trim_matches(|c| c == '"'); v.len() }
fn a4(r: &str) -> usize { let o = std::process::Command::new("echo").arg(r).output().unwrap(); let own = String::from_utf8_lossy(&o.stdout).to_string(); let v = own.trim_matches(|c| c == '"'); v.len() }
fn a5(r: &str) -> usize { let own = match r.len() { 1 => r.to_lowercase(), _ => r.to_string() }; let v = own.trim_matches(|c| c == '"'); v.len() }
fn a6(r: &str) -> usize { let m = std::collections::HashMap::from([(r.to_string(), r.to_string())]); let own = m.get(r).cloned().unwrap_or_default(); let v = own.trim_matches(|c| c == '"'); v.len() }
fn a7(r: &str) -> usize { let own: String = r.lines().map(|l| l.trim()).collect::<Vec<_>>().join("\n"); let v = own.strip_prefix(|c| c == '"').unwrap_or(&own); v.len() }
fn a8(r: &str) -> usize { let own = r.to_uppercase().trim_matches(|c| c == '"').to_string(); own.len() }
fn a9(r: &str) -> usize { r.to_uppercase().trim_matches(|c| c == '"').len() }
fn a10(r: &str) -> usize { let own = String::from_utf8(r.as_bytes().to_vec()).unwrap(); let v = own.trim_end_matches(|c| c == '"'); v.len() }
fn a11(r: &str) -> usize { let p = std::path::Path::new(r).to_string_lossy().into_owned(); let v = p.trim_end_matches(|c| c == '/'); v.len() }
fn a12(r: &str) -> usize { let own = std::env::var("CLACK_NOT_THERE").unwrap_or_default(); let v = own.trim_matches(|c| c == '"'); v.len() + r.len() }
fn main() {
    println!("1 {}", a1("\"Xyz\""));
    println!("2 {}", a2("\"Xyz\""));
    println!("3 {}", a3("\"Xyz\""));
    println!("4 {}", a4("\"Xyz\""));
    println!("5 {}", a5("\"Xyz\""));
    println!("6 {}", a6("\"Xyz\""));
    println!("7 {}", a7("\"Xyz\""));
    println!("8 {}", a8("\"Xyz\""));
    println!("9 {}", a9("\"Xyz\""));
    println!("10 {}", a10("\"Xyz\""));
    println!("11 {}", a11("\"Xyz\""));
    println!("12 {}", a12("\"Xyz\""));
}
