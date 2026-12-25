// Texts and lists that nobody gave a name last to the end of the statement they are in.
#[derive(Debug, Clone, PartialEq)] struct It { name: String, n: usize }
fn items() -> Vec<It> { vec![It { name: "one".to_string(), n: 1 }, It { name: "three".to_string(), n: 3 }] }
fn mk() -> String { " ab cd ".to_string() }
fn junk() -> usize { (0..9).map(|i| format!("junk{i}")).collect::<Vec<String>>().len() }
fn part0() {
    let b = b"ab cd".to_vec();
    let x = mk().split_whitespace().next() == Some("ab"); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().split(" ").next() == Some("ab"); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().rsplit(" ").next().map(|l| l.len()); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().split_whitespace().last().map(|l| l.len()); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().split_whitespace().find(|w| w.len() > 1).unwrap().len(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().split_whitespace().map(|w| w.trim()).max().unwrap().len(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_whitespace().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = String::from_utf8_lossy(&b).trim().split_whitespace().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = String::from_utf8_lossy(&b).trim().split(" ").next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().lines().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().splitn(2, " ").nth(1).unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().split_whitespace().collect::<Vec<_>>().len(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().split_whitespace().collect::<Vec<_>>().join("-"); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_whitespace().rev().collect::<Vec<_>>().join("-"); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().split_terminator(" ").next().is_some(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().matches("b").next().unwrap().len(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_once(" ").unwrap().1.to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().strip_prefix("ab").unwrap().trim().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().chars().rev().collect::<String>(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk()[1..].split(" ").next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    println!("{}", b.len());
}
fn part1() {
    let b = b"ab cd".to_vec();
    let x = (mk() + "x y").trim().split(" ").last().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = format!("{} {}", 1, 2).split(" ").map(|p| p.parse::<i32>().unwrap()).sum::<i32>(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split(" ").map(|p| p.trim()).filter(|p| !p.is_empty()).next().map(str::to_string); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().find(|i| i.n > 1).unwrap().name.len(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().find(|i| i.n > 1).unwrap().name.clone(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().map(|i| i.name.as_str()).max().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().max_by_key(|i| i.n).cloned(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().map(|i| &i.name).collect::<Vec<_>>().len(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().filter(|i| i.n > 1).map(|i| i.name.trim()).next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().first().unwrap().name.trim().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items()[1].name.trim().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().last().map(|i| i.name.trim().to_uppercase()); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().flat_map(|i| i.name.split("e")).next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().pop().unwrap().name.split("r").next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().into_iter().map(|i| i.name).next().unwrap().trim().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().any(|i| i.name.split("e").count() > 2); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().to_uppercase().trim().split(" ").next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split(" ").next().unwrap().trim().strip_suffix("b").unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim_matches(' ').split_whitespace().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim_start_matches(" ").split(' ').next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    println!("{}", b.len());
}
fn part2() {
    let b = b"ab cd".to_vec();
    let x = mk().trim().strip_prefix("a").unwrap().split_whitespace().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().strip_prefix("a").unwrap_or("").split_whitespace().last().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_once(' ').unwrap().0.split_whitespace().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_once(' ').map(|(a, _)| a.split('b').next().unwrap().to_string()); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().lines().map(|l| l.trim().split_whitespace().next().unwrap().to_string()).next().unwrap(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().lines().flat_map(|l| l.split_whitespace()).map(|w| w.len()).sum::<usize>(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().replace("a", "x").trim().split_whitespace().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = if mk().trim().split_whitespace().next() == Some("ab") { 1 } else { 2 }; let j = junk(); println!("{:?} {}", x, j);
    let x = match mk().trim().split_whitespace().next() { Some("ab") => 1, Some(_) => 2, None => 3 }; let j = junk(); println!("{:?} {}", x, j);
    let x = match mk().trim().split_whitespace().nth(1) { Some(w) => w.len() + w.trim().len(), None => 0 }; let j = junk(); println!("{:?} {}", x, j);
    let x = { let mut n = 0; for w in mk().trim().split_whitespace() { n += w.len(); } n }; let j = junk(); println!("{:?} {}", x, j);
    let x = { let mut n = 0; while let Some(w) = mk().trim().split_whitespace().nth(n) { n += 1; if w == "zz" { break; } } n }; let j = junk(); println!("{:?} {}", x, j);
    let x = { let t = mk(); let w = t.trim().split_whitespace().next(); w.map(|x| x.to_string()) }; let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_whitespace().next().map(|w| w.to_owned()).unwrap_or_default(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_whitespace().next().and_then(|w| w.chars().next()); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_whitespace().zip(mk().trim().split_whitespace().rev()).map(|(a, b)| format!("{a}{b}")).collect::<Vec<_>>(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_whitespace().chain("x y".split_whitespace()).map(str::to_string).collect::<Vec<String>>(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().split_whitespace().enumerate().map(|(i, w)| (i, w.to_string())).last(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().char_indices().filter(|(_, c)| *c == 'b').map(|(i, _)| i).next(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().find("cd").map(|i| mk().trim()[i..].to_string()); let j = junk(); println!("{:?} {}", x, j);
    println!("{}", b.len());
}
fn part3() {
    let b = b"ab cd".to_vec();
    let x = mk().trim().get(0..2).unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().as_str().trim().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().as_bytes().iter().filter(|c| **c == b'a').count(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().as_bytes().first().copied(); let j = junk(); println!("{:?} {}", x, j);
    let x = mk().trim().bytes().max(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().map(|i| i.name.clone()).collect::<Vec<_>>().iter().map(|s| s.trim()).max().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().map(|i| i.name.clone()).collect::<Vec<_>>().join(",").split(",").last().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().get(1).map(|i| i.name.split_whitespace().next().unwrap().to_string()); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().find(|i| i.n > 1).map(|i| i.name.as_str()).unwrap_or("none").to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().min_by_key(|i| i.n).map(|i| &i.name).unwrap().split("n").next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().iter().partition::<Vec<&It>, _>(|i| i.n > 1).0.len(); let j = junk(); println!("{:?} {}", x, j);
    let x = items().split_first().map(|(a, rest)| (a.name.trim().to_string(), rest.len())); let j = junk(); println!("{:?} {}", x, j);
    let x = items().chunks(1).map(|c| c[0].name.trim().to_string()).last(); let j = junk(); println!("{:?} {}", x, j);
    let x = items()[..1].iter().map(|i| i.name.trim()).next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = Some(mk()).as_deref().unwrap_or("").trim().split_whitespace().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = Some(mk()).unwrap().trim().split_whitespace().next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = Some(mk()).as_ref().map(|s| s.trim()).unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = vec![mk(), mk()].concat().split_whitespace().last().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    let x = vec![mk()].iter().map(|s| s.trim()).next().unwrap().split(' ').next().unwrap().to_string(); let j = junk(); println!("{:?} {}", x, j);
    println!("{}", b.len());
}
fn main() { part0(); part1(); part2(); part3(); }
