fn sep(c: char) -> bool { c == ';' || c == ' ' }
struct Words { all: Vec<String> }
impl Words {
    fn split(&self, f: impl Fn(&str) -> bool) -> usize { self.all.iter().filter(|w| f(w)).count() }
    fn long(&self, n: usize) -> bool { self.all.iter().any(|w| w.len() > n) }
}
fn main() {
    println!("{:?}", "a b,c".split(|c: char| c == ' ' || c == ',').collect::<Vec<_>>());
    println!("{:?} {:?}", "x; y".split(sep).collect::<Vec<_>>(), "a,b;c".split([',', ';']).collect::<Vec<_>>());
    println!("{:?}", "a,b;c".split(&[',', ';'][..]).map(|p| p.len()).sum::<usize>());
    println!("[{}] [{}] [{}]", "  xx- ".trim_matches(|c| c == ' ' || c == '-'), "--a-".trim_start_matches(|c| c == '-'), "aéé".trim_end_matches(|c| c == 'é'));
    println!("[{}] [{}]", "---".trim_matches(|c| c == '-'), "".trim_matches(|c| c == '-'));
    println!("{} {} {}", "ab".starts_with(|c: char| c == 'a'), "ab".ends_with(|c: char| c == 'a'), "".starts_with(|c: char| c != 'x'));
    println!("{:?} {:?} {:?}", "héllo".find(|c: char| c == 'l'), "héllo".rfind(|c: char| c == 'l'), "héllo".find(|c: char| c == 'z'));
    println!("{} {}", "a;b".contains(sep), "ab".contains(['x', 'b']));
    println!("{:?}", "a\nb\n\nc\n".split_inclusive(|c| c == '\n').collect::<Vec<_>>());
    println!("{:?} {:?}", "a.b.c".rsplit(|c| c == '.').collect::<Vec<_>>(), "a.b.".split_terminator(|c| c == '.').collect::<Vec<_>>());
    println!("{:?} {:?}", "é b c".split_once(|c: char| c == ' '), "k=v=w".splitn(2, |c| c == '=').collect::<Vec<_>>());
    println!("{:?} {:?}", "1ab".strip_prefix(|c: char| c == '1'), "ab".strip_suffix(|c: char| c == 'a'));
    let w = Words { all: vec!["one".to_string(), "three".to_string()] };
    println!("{} {}", w.split(|s| s.len() > 3), w.long(5));
    let v = vec![1i64, 3, 5, 5];
    println!("{:?} {:?} {}", v.binary_search_by(|n| n.cmp(&3)), v.binary_search_by(|n| n.cmp(&4)), v.partition_point(|n| *n < 5));
    println!("{:?}", v.binary_search_by_key(&6, |n| n * 2));
    println!("{:?} {:?}", v.iter().rposition(|n| *n == 3), v.iter().map(|n| n + 1).rposition(|n| n == 9));
    println!("{:?}", v.iter().scan(0i64, |sum, n| { *sum += n; if *sum > 9 { None } else { Some(*sum) } }).collect::<Vec<_>>());
    println!("{:?} {:?}", v.iter().copied().reduce(|a, b| a * 10 + b), Vec::<i64>::new().into_iter().reduce(|a, b| a + b));
    let r: Result<i64, String> = v.iter().try_fold(0i64, |a, n| if *n > 3 { Err(format!("{n} after {a}")) } else { Ok(a + n) }); println!("{:?}", r);
    let r: Result<(), String> = v.iter().try_for_each(|n| { print!("{n} "); if *n > 1 { Err("stop".to_string()) } else { Ok(()) } }); println!("{:?}", r);
    let mut o: Option<Vec<i64>> = None; o.get_or_insert_with(|| vec![1]).push(2); o.get_or_insert_with(|| vec![9]).push(3); println!("{:?}", o);
    if let Some(l) = o.as_mut() { l.push(4); } println!("{:?}", o.as_ref().map(|l| l.len()));
}
