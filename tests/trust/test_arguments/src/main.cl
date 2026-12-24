mod iso;
fn main() { println!("hi"); }
#[test]
fn top() { println!("from top"); }
#[test]
#[ignore = "slow"]
fn slow() { println!("from slow"); }
#[test]
#[should_panic(expected = "boom")]
fn boom() { panic!("boom"); }
