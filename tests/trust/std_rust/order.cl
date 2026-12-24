fn main() {
    let a: Option<i64> = Some(2); let n: Option<i64> = None; println!("{} {} {} {} {}", a > Some(1), a < Some(1), n < a, a >= a, n > a);
    let s = "ab:c"; if s.find(':') > Some(1) { println!("later"); } println!("{}", s.find(':') > Some(1)); let k: Option<usize> = s.find(':'); println!("{}", k > Some(5));
    let t = (1, "b"); println!("{} {} {}", t < (1, "c"), t > (0, "z"), t <= (1, "b"));
    let v = vec![1, 2, 3]; println!("{} {} {}", v < vec![1, 3], v > vec![1, 2], [1, 2] >= [1, 2]);
    let f = (f64::NAN, 1); println!("{} {} {}", f < (1.0, 1), f >= (1.0, 1), f <= f);
    let r: Result<i64, String> = Ok(1); let q: Result<i64, String> = Err("a".to_string()); println!("{} {} {}", r < q, q < r, q <= q);
}
