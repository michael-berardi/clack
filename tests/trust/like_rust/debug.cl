#[derive(Debug, Clone)]
struct P { name: String, n: i64, tags: Vec<String>, o: Option<i64> }
#[derive(Debug, Clone)]
struct Node { v: i64, kids: Vec<Node> }
#[derive(Debug, Clone)]
struct Pair(i64, String);
#[derive(Debug, Clone)]
struct Unit;
#[derive(Debug, Clone)]
enum E { Off, One(i64), Two(String, P), Named { a: u8, b: char } }
fn main() {
    let p = P { name: "a \"b\"".to_string(), n: -3, tags: vec!["x".to_string(), "y".to_string()], o: Some(4) };
    println!("{:?} {p:?}", p);
    println!("{:?}", Node { v: 1, kids: vec![Node { v: 2, kids: Vec::new() }, Node { v: 3, kids: vec![Node { v: 4, kids: Vec::new() }] }] });
    println!("{:?} {:?}", Pair(1, "z".to_string()), Unit);
    println!("{:?} {:?} {:?} {:?}", E::Off, E::One(5), E::Two("t".to_string(), p.clone()), E::Named { a: 7, b: 'c' });
    println!("{:?} {:?}", (1, "two", 3.5), (1,));
    println!("{:?} {:?}", vec![(1, true)], Some(p.clone()));
    let r: Result<Unit, E> = Err(E::One(1)); println!("{:?}", r);
    #[derive(Debug)] struct In { q: i64 } println!("{:?} [{:>12}]", In { q: 1 }, format!("{:?}", In { q: 22 }));
    println!("{:?}", &p.tags); println!("{:?}", [1u8, 2u8]);
}
