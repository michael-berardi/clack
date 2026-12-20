#[total]
pub fn max_i64(a: i64, b: i64) -> i64
    ensures { result >= a && result >= b }
{
    if a >= b {
        a
    } else {
        b
    }
}

#[total]
pub fn clamp(x: i64, lo: i64, hi: i64) -> i64
    requires { lo <= hi }
    ensures { result >= lo && result <= hi }
{
    if x < lo {
        lo
    } else if x > hi {
        hi
    } else {
        x
    }
}

#[total]
pub fn safe_div(a: i64, b: i64) -> i64
    requires { a >= 0 && a <= 1000000 && b > 0 && b <= 1000000 }
    ensures { result >= 0 }
{
    a / b
}

#[total]
pub fn bounded_avg(a: i64, b: i64) -> i64
    requires { a >= 0 && a <= 1000000 && b >= 0 && b <= 1000000 }
    ensures { result >= 0 && result <= 1000000 }
{
    (a + b) / 2
}

fn main() {
    println!("max(3, 9) = {}", max_i64(3, 9));
    println!("clamp(150, 0, 100) = {}", clamp(150, 0, 100));
    println!("safe_div(84, 2) = {}", safe_div(84, 2));
    println!("bounded_avg(10, 20) = {}", bounded_avg(10, 20));
}

#[test]
fn test_contracts() {
    assert_eq!(max_i64(3, 9), 9);
    assert_eq!(max_i64(12, 4), 12);
    assert_eq!(clamp(-5, 0, 100), 0);
    assert_eq!(clamp(50, 0, 100), 50);
    assert_eq!(clamp(999, 0, 100), 100);
    assert_eq!(safe_div(84, 2), 42);
    assert_eq!(bounded_avg(10, 20), 15);
    assert_eq!(bounded_avg(1000000, 1), 500000);
}
