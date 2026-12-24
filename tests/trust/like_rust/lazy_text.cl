use std::sync::LazyLock; static T: LazyLock<String> = LazyLock::new(|| "b".to_string()); fn t() -> &'static str { &T } fn main() { println!("{}", t()); }
