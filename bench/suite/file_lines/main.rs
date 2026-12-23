use std::fs;

fn main() {
    let mut text = String::new();
    for i in 0..1060000 {
        if i > 0 { text.push('\n'); }
        text.push_str(&format!("line {} payload-abcdefghijklmnopqrstuvwxyz", i));
    }
    let wrote = text.len();
    fs::write("lines.tmp", &text).unwrap();
    let back = fs::read_to_string("lines.tmp").unwrap();
    let mut lines: i64 = 0;
    let mut total: i64 = 0;
    for l in back.lines() {
        lines += 1;
        total += l.len() as i64;
    }
    fs::remove_file("lines.tmp").unwrap();
    println!("wrote={} lines={} sum={}", wrote, lines, total);
}
