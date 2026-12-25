// The text in a json value may be looked at and stored more than once.
struct App { name: String, version: String }
type Call = Box<dyn Fn(&str) -> usize>;
fn first(v: Json) -> App {
    let mut app = App { name: "", version: "" };
    let text = v.as_str().unwrap_or("");
    if text == "abc" { app.name = text; }
    if text != "" { app.version = text; }
    app
}
fn main() {
    let c: Call = Box::new(|s: &str| s.len()); println!("{}", c("ab"));
    let v = std::json::parse("\"abc\"").unwrap();
    let app = first(v.clone());
    println!("{}|{}", app.name, app.version);
    println!("{} {}", plain(v.clone(), true), plain(v.clone(), false));
    let a = v.as_str().unwrap(); let b = a; let d = a; println!("{a}{b}{d}");
    let a = v.as_str().expect("text"); let b = a; let d = a; println!("{a}{b}{d}");
    let a = v.as_str().unwrap_or_default(); let b = a; let d = a; println!("{a}{b}{d}");
}
// Programs from before `Option<&str>` use the text without taking it out.
fn plain(v: Json, other: bool) -> String { let t = if other { v.as_str() } else { String::new() }; t + "!" }
