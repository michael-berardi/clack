// The text that a library function gives is a `String` of its own, also where no type is written: what is put into it is copied.
fn read(p: &str) -> Result<String, String> {
    let mut s = std::fs::read_to_string(p)?;
    {
        let x = String::from("?");
        s.push_str(&x);
    }
    Ok(s)
}

fn main() {
    std::fs::write("owned_builtin_empty", "").unwrap();
    let mut s = std::fs::read_to_string("owned_builtin_empty").unwrap();
    for i in 0..3 {
        let x = format!("{} ", i);
        s.push_str(&x);
    }
    println!("{}", s.trim());
    std::env::set_var("CLACK_OWNED_TEXT", "home");
    let mut e = std::env::var("CLACK_OWNED_TEXT").unwrap();
    {
        let x = String::from("/x");
        e.push_str(x.as_str());
    }
    println!("{}", e);
    let r = std::env::var("CLACK_OWNED_TEXT");
    let mut later = r.expect("it is set");
    {
        let x = String::from("/y");
        let to = &mut later;
        to.push_str(&x);
    }
    println!("{}", later);
    let mut none = std::fs::read_to_string("owned_builtin_missing").unwrap_or_default();
    {
        let x = String::from("none");
        none.push_str(&x);
    }
    println!("{}", none);
    if let Ok(mut m) = std::fs::read_to_string("owned_builtin_empty") {
        {
            let x = String::from("matched");
            m.push_str(&x);
        }
        println!("{}", m);
    }
    println!("{}", read("owned_builtin_empty").unwrap());
    std::fs::remove_file("owned_builtin_empty").unwrap();
}
