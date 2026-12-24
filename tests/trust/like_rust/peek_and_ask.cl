fn main() {
    let line = "a b\tc";
    let mut n = 0;
    let mut chars = line.chars().peekable();
    while let Some(c) = chars.next() {
        let blank = chars.peek().is_none_or(|n| n.is_whitespace());
        let some = chars.peek().is_some_and(|n| n.is_alphabetic());
        if blank { n += 1; }
        println!("{c:?} {blank} {some}");
    }
    let mut it = vec![1u32, 2, 3].into_iter().peekable();
    while let Some(x) = it.next() { println!("{x} {}", it.peek().is_none_or(|n| n.is_power_of_two())); }
    println!("{n}");
}
