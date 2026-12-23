// The names of the library's own types can be written out.
fn run(s: String) -> ProcessOutput { std::process::run("echo", vec![s]) }
fn same(r: ProcessOutput) -> String { r.stdout.trim() }
fn third(v: &Json) -> String { std::json::stringify(v.array_get(2)) }
fn main() { println!("{}", same(run("hi".to_string()))); let v = std::json::parse("[1,2,{\"a\":3}]").unwrap(); println!("{} {}", third(&v), v.at(2).object_get("a")); }
