use std::collections::HashMap;
struct Row<'a> { key: &'a str, parts: Vec<&'a str> }
fn fields(line: &str) -> Vec<&str> { line.split(',').map(|p| p.trim()).collect() }
fn rows(text: &str) -> Vec<Row> { let mut out = Vec::new(); for l in text.lines() { if l.is_empty() { continue; } let (k, r) = l.split_once(':').unwrap_or((l, "")); out.push(Row { key: k.trim(), parts: fields(r) }); } out }
fn longest<'a>(v: &Vec<&'a str>) -> &'a str { let mut best = ""; for x in v { if x.len() > best.len() { best = x; } } best }
fn last<'a>(v: &[&'a str]) -> Option<&'a str> { if v.is_empty() { None } else { Some(v[v.len() - 1]) } }
fn own(v: &Vec<&str>) -> Vec<String> { v.iter().map(|x| x.to_string()).collect() }
fn main() {
    let t = String::from("a: 1, 22 ,3\n\nb:\nc : x,yyy\r\nd");
    let rs = rows(&t);
    for r in &rs { println!("{} {:?} [{}] {:?}", r.key, r.parts, longest(&r.parts), last(&r.parts)); }
    let mut words: Vec<&str> = t.split(|c: char| !c.is_alphanumeric()).filter(|w| !w.is_empty()).collect();
    words.sort(); words.dedup(); println!("{:?} {}", words, words.join("-"));
    let p = words.pop(); let q = words[0]; words.push("lit"); println!("{:?} {} {:?} {:?}", p, q, own(&words), words.first());
    let mut m: HashMap<&str, i32> = HashMap::new(); for w in &words { *m.entry(w).or_insert(0) += 1; } println!("{}", m.len());
    let mut it = t.lines(); println!("{:?} {:?}", it.next(), it.next());
    let v2 = { let mut v = vec!["z", words[1]]; v.insert(1, &t[0..1]); v }; println!("{:?} {}", v2, longest(&v2));
    let n: usize = t.lines().map(|l| l.split(',').count()).sum(); println!("{n}");
    let pairs: Vec<(usize, &str)> = t.lines().enumerate().map(|(i, l)| (i, l.trim())).collect(); println!("{:?}", pairs);
    let csv: Vec<Vec<&str>> = t.lines().map(|l| l.split(',').collect()).collect(); println!("{:?}", csv);
    let first: Vec<&str> = csv.iter().map(|r| r[0]).collect(); println!("{:?}", first);
}
