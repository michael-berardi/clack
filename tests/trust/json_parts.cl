struct Doc {
    body: Json, names: Vec<String>
}

fn child(a: &Json, i: usize) -> Json {
    a.at(i)
}

fn field(a: &Json, k: &str) -> Json {
    a.get(k)
}

fn early(a: &Json, k: &str) -> Json {
    if a.has(k) {
        return a.get(k);
    } std::Json::null()
}

fn picked(a: &Json, first: bool) -> Json {
    if first {
        a.at(0)
    } else {
        a.at(1)
    }
}

fn matched(a: &Json, i: i64) -> Json {
    match i {
        0 => a.at(0), _ => a.at(1)
    }
}

fn deep(a: &Json) -> Json {
    a.at(0).get("a")
}

fn body(d: &Doc) -> Json {
    d.body.get("list")
}

fn boxed(a: &Json) -> Option<Json> {
    Some(a.at(1))
}

fn bytes(s: &str) -> Vec<u8> {
    s.as_bytes().to_vec()
}

fn letbytes(s: &str) -> Vec<u8> {
    let b = s.as_bytes();
    b.to_vec()
}

fn held(a: &Json) -> Json {
    let c = a.at(0);
    c
}

fn main() {
    let j = std::json::parse("[{\"a\":[1,2]},{\"a\":\"two\"}]").unwrap();
    let mut out: Vec<Json> = Vec::new();
    out.push(child(&j, 0));
    out.push(field(&j.at(0), "a"));
    out.push(early(&j.at(1), "a"));
    out.push(picked(&j, true));
    out.push(picked(&j, false));
    out.push(matched(&j, 0));
    out.push(matched(&j, 5));
    out.push(deep(&j));
    out.push(boxed(&j).unwrap());
    out.push(held(&j));
    out.push(j.at(1));
    let c = child(&j, 1);
    c.set("new", std::Json::int(7));
    out.push(c);
    for o in &out {
        println!("{}", o.stringify());
    }
    let d = Doc {
        body: std::json::parse("{\"list\":[1,2,3]}").unwrap(), names: vec!["a"]
    };
    println!("{} {}", body(&d).stringify(), d.names.len());
    let text = format!("{}-{}", "abc", j.len());
    let mut b = bytes(&text);
    b[0] = 90;
    let l = letbytes(&text);
    println!("{} {} {} {}", b.len(), l[0], b[0], text);
    println!("{}", j.stringify());
}
