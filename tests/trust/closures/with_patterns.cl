#[derive(Debug, Clone)]
struct Pane { id: i64, at: (i64, i64), name: String }
enum Ev { Key(char, bool), Size { w: i64, h: i64 }, Quit }
fn find<'a>(v: &'a Vec<Pane>, name: &str) -> Option<&'a Pane> { v.iter().find(|p| p.name == name) }
fn main() {
    let v = vec![("a".to_string(), 1i64), ("b".to_string(), 2)];
    println!("{:?}", v.iter().map(|(k, x)| format!("{k}={x}")).collect::<Vec<_>>());
    for (n, (k, x)) in v.iter().enumerate() { print!("{n}{k}{x} "); }
    println!("{:?} {:?}", v.iter().find(|(k, _)| k == "b").map(|(_, x)| x), v.iter().map(|&(_, x)| x).sum::<i64>());
    let panes = vec![Pane { id: 1, at: (0, 5), name: "one".to_string() }, Pane { id: 2, at: (3, 4), name: "two".to_string() }];
    println!("{:?}", panes.iter().map(|Pane { id, at: (x, y), .. }| id + x * y).collect::<Vec<_>>());
    println!("{:?}", find(&panes, "two").map(|p| p.at));
    let evs = vec![Ev::Key('a', true), Ev::Size { w: 2, h: 3 }, Ev::Quit, Ev::Key('b', false)];
    println!("{:?}", evs.iter().map(|e| match e { Ev::Key(c @ ('a' | 'b'), up) => format!("{c}{up}"), Ev::Size { w, h } if w < h => (w * h).to_string(), _ => "-".to_string() }).collect::<Vec<_>>());
    println!("{}", evs.iter().filter(|e| matches!(e, Ev::Key(_, true) | Ev::Quit)).count());
    let pairs = vec![(Some(1i64), 2i64), (None, 3), (Some(4), 0)];
    println!("{:?}", pairs.iter().filter_map(|(a, b)| if let Some(a) = a && *b > 0 { Some(a * b) } else { None }).collect::<Vec<_>>());
    println!("{:?}", pairs.iter().map(|p| match p { (Some(n), _) | (None, n) => *n }).collect::<Vec<i64>>());
    let mut out = Vec::new();
    'rows: for r in (0..4).filter(|r| r % 3 != 1) {
        for c in (0..5).map(|c| c * r) { if c > 4 { continue 'rows; } if c == 4 { break 'rows; } out.push((r, c)); }
        out.push((r, 9));
    }
    println!("{:?}", out);
    let grid = vec![vec![1i64, 2], vec![3, 4], vec![5, 6]]; let mut seen = Vec::new();
    'all: for x in grid.iter().flat_map(|r| r.iter()) { for y in 0..3 { if *x == 2 { continue 'all; } if *x == 5 { break 'all; } if y == 1 { break; } seen.push(x + y); } }
    println!("{:?}", seen);
    let got = 'look: { for (k, x) in v.iter().rev() { if *x < 2 { break 'look k.clone(); } } "none".to_string() }; println!("{got}");
    let first = |v: &[i64]| -> Option<i64> { match v { [] => None, [a, ..] => Some(*a) } }; println!("{:?}", first(&[7, 8]));
    let mut it = v.iter().peekable(); while let Some((k, _)) = it.next() { print!("{k}{}", if it.peek().is_some() { "," } else { "\n" }); }
}
