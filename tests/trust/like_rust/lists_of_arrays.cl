struct Named { all: Vec<i32> }
fn main() {
    let v: Vec<i32> = Vec::from([1, 2]); println!("{:?}", v);
    let v: Vec<u8> = Vec::from("ab"); println!("{:?}", v);
    let a = ["a".to_string(), "b".to_string()]; let v: Vec<String> = Vec::from(a); println!("{:?}", v);
    let b: [String; 2] = v.try_into().unwrap(); println!("{:?}", b);
    let v = Vec::from(&b[..1]); println!("{:?} {:?}", v, b);
    let w: Vec<String> = Vec::from(String::from("x").into_bytes()).iter().map(|b| b.to_string()).collect(); println!("{:?}", w);
    let c: Result<[i32; 3], Vec<i32>> = vec![1, 2].try_into(); println!("{:?}", c);
    let n = Named { all: [1, 2, 3].into() }; println!("{:?}", n.all);
    let e: [u8; 0] = Vec::new().try_into().unwrap(); println!("{:?}", e);
    let mut z = vec![1, 2, 3]; for (x, y) in z.iter_mut().zip([5, 6]) { *x = y; } println!("{:?}", z);
}
