/* What std gives as a text has all methods of a text, also those that are written in Clack. */
fn main() {
    let r = std::process::run("/bin/echo", vec!["  a b ".to_string()]);
    println!("[{}] [{}] {}", r.stdout.trim_ascii(), r.stdout.trim(), r.stderr.trim_ascii().len());
    println!("[{}]", std::process::run("/bin/echo", vec!["c".to_string()]).stdout.trim_ascii_end());
    let j = std::json::parse("{\"a\":\" x \"}").unwrap();
    println!("[{}] [{}]", j.get("a").as_str().trim_ascii(), j.get("a").as_str().trim_ascii_start());
    let out = r.stdout;
    println!("{}", out.trim_ascii().len());
}
