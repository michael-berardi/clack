use serde_json::Value;

fn window(value: Option<&Value>, name: &str) -> Result<Option<i64>, String> {
    let value = match value {
        None | Some(Value::Null) => return Ok(None),
        Some(value) => value,
    };
    let Some(object) = value.as_object() else {
        return Err(format!("{name} is not an object"));
    };
    let Some(n) = object.get("n").and_then(Value::as_i64) else {
        return Err(format!("{name} n is missing"));
    };
    Ok(Some(n))
}

fn main() {
    let v: Value = serde_json::from_str("{\"w\":{\"n\":3}}").unwrap();
    println!("{:?}", window(v.get("w"), "w"));
}
