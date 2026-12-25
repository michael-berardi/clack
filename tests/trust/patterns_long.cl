// Long lists and arrays: what is between the first and the last parts is in no pattern.
fn ends(v: [bool; 100]) -> i64 { match v { [true, ..] => 1, [.., false] => 2, [false, .., true] => 3 } }
fn main() {
    let v = [1; 100];
    let [a, ..] = v;
    println!("{} {}", a, ends([false; 100]));
    match v.as_slice() { [_, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _, _] => println!("66"), _ => println!("other") }
}
