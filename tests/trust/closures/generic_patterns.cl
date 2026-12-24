// Every pattern, struct pattern and loop value in generic code. What this prints is generic_patterns.txt.
#[derive(Debug, Clone)]
struct Pair<A, B> { a: A, b: B }
enum Tree<T> { Leaf(T), Two { l: Box<Tree<T>>, r: Box<Tree<T>> } }
fn show<T: std::fmt::Debug>(x: T) -> String { format!("<{:?}>", x) }
fn sum(t: &Tree<i64>) -> i64 { match t { Tree::Leaf(n @ 1..=5) => *n * 10, Tree::Leaf(n) => *n, Tree::Two { l, r } => sum(l) + sum(r) } }
fn ends<T: Clone>(v: &[T]) -> Option<(T, T)> { match v { [a, .., b] => Some((a.clone(), b.clone())), [a] => Some((a.clone(), a.clone())), _ => None } }
fn main() {
    let m = vec![1, 2];
    println!("{}", match Some(3) { Some(m @ 1..=5) => show(m), _ => show(0) });
    let p = Pair { a: 1, b: "x".to_string() };
    let Pair { a, ref b } = p; println!("{} {}", show(a), show(b));
    let t = Tree::Two { l: Box::new(Tree::Leaf(3)), r: Box::new(Tree::Leaf(9)) }; println!("{}", sum(&t));
    println!("{:?} {:?} {:?}", ends(&vec!["a".to_string(), "b".to_string(), "c".to_string()]), ends(&[1]), ends::<i64>(&[]));
    if let [first, rest @ ..] = m.as_slice() { println!("{} {}", show(first), rest.len()); }
    let f: Box<dyn Fn(i64) -> i64> = Box::new(move |x| match x { k @ (1 | 2) => k + m[0], _ => 0 }); println!("{}", f(2));
    let x = loop { break Some(4); }; println!("{}", show(x));
    let y = 'a: { if f(1) > 1 { break 'a "yes".to_string(); } "no".to_string() }; println!("{}", show(y));
    for i in 0..3 { let z = loop { if i > 1 { break; } break; }; let _ = z; }
}
