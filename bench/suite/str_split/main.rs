fn main() {
    let mut text = String::new();
    for i in 0..340000 {
        if i > 0 { text.push('\n'); }
        for w in 0..10 {
            if w > 0 { text.push(' '); }
            text.push_str(&format!("wd{}", (i * 10 + w) % 977));
        }
    }
    let lines: Vec<&str> = text.lines().collect();
    let mut words: i64 = 0;
    let mut bytes: i64 = 0;
    for l in 0..lines.len() {
        let parts: Vec<&str> = lines[l].split(' ').collect();
        words += parts.len() as i64;
        for p in 0..parts.len() {
            bytes += parts[p].len() as i64;
        }
    }
    println!("text={} lines={} words={} bytes={}", text.len(), lines.len(), words, bytes);
}
