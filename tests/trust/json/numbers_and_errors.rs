fn main() {
    let list: Vec<f64> = vec![0.0, -0.0, 1.0, 0.1, 123456789.125, 1e14, 1e15, 1.5e15, 1e16, 1.5e16, 1.2345678901234567e16, 1e17, 1e20, 1e21, 0.001, 0.0001, 0.00001, 0.0000123, 0.000001, 1e-7, 1.7976931348623157e308, 5e-324, 0.3, 2.0, 100.0, 9007199254740993.0];
    println!("{}", serde_json::to_string(&list).unwrap());
    let small: Vec<f32> = vec![0.0, 0.1, 1.0, 16777216.0, 1e10, 1e13, 1.5e13, 1e15, 1e16, 1e17, 3.4028235e38, 1e-5, 1e-6, 1e-45, 0.3];
    println!("{}", serde_json::to_string(&small).unwrap());
    println!("{}", serde_json::to_value(&small).unwrap());
    let text = "quote \" slash \\ / tab \t nl \n cr \r bell \u{7} bs \u{8} ff \u{c} del \u{7f} é 漢 🎉 \u{2028}".to_string();
    println!("{}", serde_json::to_string(&text).unwrap());
    let whole: Vec<i64> = vec![-9223372036854775808, 9223372036854775807, 0];
    println!("{}", serde_json::to_string(&whole).unwrap());
    let big: Vec<u64> = vec![18446744073709551615];
    println!("{}", serde_json::to_string(&big).unwrap());
    for s in vec!["1", "-0", "0", "01", "1.", "1.0", "1e5", "1E+2", "-", "1e", "18446744073709551615", "18446744073709551616", "-9223372036854775808", "-9223372036854775809", "1e400", "tru", "true", "\"a", "\"\\x\"", "\"\\ud800\"", "\"\\ud83c\\udf89\"", "[1,2", "[1,]", "[1 2]", "{\"a\" 1}", "{\"a\":1 \"b\":2}", "{1:2}", "{", "[", "[}", "1 2", " \n [ 1 ,\n x ]", "\"\u{1}\"", "nulL", "{\"a\":1,\"a\":2}", "\"\\u12\"", "\"\\uZZZZ\"", "{\"a\":}", "{\"a\"", "{\"a\":1,"] {
        match serde_json::from_str::<serde_json::Value>(s) {
            Ok(v) => println!("{} => {}", s, v),
            Err(e) => println!("{} => {} [{} {}] {} {} {}", s, e, e.line(), e.column(), e.is_syntax(), e.is_eof(), e.is_data()),
        }
    }
}
