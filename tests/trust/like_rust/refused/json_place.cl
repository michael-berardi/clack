// CL6001
fn main() { let j = std::json::parse("[1]").unwrap(); println!("{}", j.at("b")); }
