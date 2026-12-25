// A closure says where the text is cut, and nothing written here says that it is a text.
fn f1(value: &str) -> usize { let a = value.split_whitespace().collect::<Vec<_>>().join(" "); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f2(value: &str) -> usize { let a = vec![value].join(" "); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f3(value: &str) -> usize { let l = value.split_whitespace().collect::<Vec<_>>(); let a = l.join(" "); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f4(value: &str) -> usize { let a = value.replace("  ", " "); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f5(value: &str) -> usize { let a = value.to_uppercase(); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f6(value: &str) -> usize { let a = value.repeat(2); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f7(value: &str) -> usize { let a = value.split(' ').map(|x| x.to_string()).collect::<Vec<_>>().concat(); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f8(value: &str) -> usize { let a = Some(value.to_string()).unwrap(); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f9(value: &str) -> usize { let a = String::from_utf8_lossy(value.as_bytes()).to_string(); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f10(value: &str) -> usize { let a = String::from_utf8(value.as_bytes().to_vec()).unwrap(); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f11(value: &str) -> usize { let a = if value.len() > 2 { value.to_lowercase() } else { value.to_string() }; let b = a.trim_matches(|c| c == '"'); b.len() }
fn f12(value: &str) -> usize { let (a, _) = (value.to_lowercase(), 1); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f13(value: &str) -> usize { let v = vec![value.to_lowercase()]; for a in v { let b = a.trim_matches(|c| c == '"'); return b.len(); } 0 }
fn f14(value: &str) -> usize { let a = value.lines().map(|x| x.trim()).collect::<Vec<_>>().join("\n"); let b = a.strip_prefix(|c| c == '"').unwrap(); b.len() }
fn f15(value: &str) -> usize { let a = value.chars().filter(|c| *c != 'x').collect::<String>(); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f16(value: &str) -> usize { let mut m = std::collections::HashMap::new(); m.insert(1, value.to_string()); let a = m.remove(&1).unwrap(); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f17(value: &str) -> usize { let a = [value, value].join("-"); let b = a.trim_matches(|c| c == '"'); b.len() }
fn f18(value: &str) -> usize { let a = value.split(' ').next().unwrap_or("").to_string() + "x"; let b = a.trim_matches(|c| c == '"'); b.len() }
fn main() {
    println!("{}", f1("\"some long  value for the heap\""));
    println!("{}", f2("\"some long  value for the heap\""));
    println!("{}", f3("\"some long  value for the heap\""));
    println!("{}", f4("\"some long  value for the heap\""));
    println!("{}", f5("\"some long  value for the heap\""));
    println!("{}", f6("\"some long  value for the heap\""));
    println!("{}", f7("\"some long  value for the heap\""));
    println!("{}", f8("\"some long  value for the heap\""));
    println!("{}", f9("\"some long  value for the heap\""));
    println!("{}", f10("\"some long  value for the heap\""));
    println!("{}", f11("\"some long  value for the heap\""));
    println!("{}", f12("\"some long  value for the heap\""));
    println!("{}", f13("\"some long  value for the heap\""));
    println!("{}", f14("\"some long  value for the heap\""));
    println!("{}", f15("\"some long  value for the heap\""));
    println!("{}", f16("\"some long  value for the heap\""));
    println!("{}", f17("\"some long  value for the heap\""));
    println!("{}", f18("\"some long  value for the heap\""));
}
