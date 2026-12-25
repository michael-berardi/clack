{ use std::cmp::Ordering::*; let v = match 1.cmp(&2) { Less => "less", Equal => "same", Greater => "more" }; println!("{}", v); }
