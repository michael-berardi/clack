fn mk(p: &Vec<i32>) -> i32 { p[0] }
fn sl(p: &[i32]) -> i32 { p[0] }
fn main() { let all = vec![1, 2, 3, 4]; println!("{} {} {}", mk(&all), sl(&all), sl(&all[1..])); }
