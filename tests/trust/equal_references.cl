// Two references are equal when what they refer to is, also in an option, a list, a tuple and a Result.
#[derive(Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
struct Row { slot: i64, id: Option<String> }
struct Run { rows: Option<Vec<Row>>, written: bool }
fn rows() -> Vec<Row> { vec![Row { slot: 1, id: Some("x".into()) }] }
fn first(v: &[Row]) -> Result<&Row, String> { v.first().ok_or("none".to_string()) }
fn main() {
    let run = Run { rows: Some(rows()), written: true }; let same = rows(); let other = vec![Row { slot: 2, id: None }];
    println!("{} {}", run.rows.as_ref() == Some(&same), run.written && run.rows.as_ref() != Some(&other));
    let none: Option<&Vec<Row>> = None;
    println!("{} {} {}", none == Some(&same), none == None, run.rows.as_ref() == none);
    let (a, b) = ("x".to_string(), "x".to_string());
    println!("{} {}", Some(&a) == Some(&b), Some(a.as_str()) == Some("x"));
    println!("{} {}", vec![&a, &b] == vec![&b, &a], (&a, 1) == (&b, 1));
    println!("{} {}", first(&same) == first(&rows()), first(&[]) == first(&other));
    println!("{} {}", Some(&same[0]) < Some(&other[0]), same.first() == same.last());
}
