#[derive(Clone, Copy, Debug, PartialEq)]
struct Q { a: [u8; 4], n: i32 }
struct S { rows: [[i32; 2]; 2], names: [String; 2] }
fn change(mut a: [i32; 3]) -> [i32; 3] { a[0] = 9; a }
fn twice<T: Copy>(a: [T; 2]) -> ([T; 2], [T; 2]) { let b = a; (a, b) }
fn main() {
    let mut v = [1, 2, 3]; let w = v; v[0] = 7; println!("{:?} {:?}", v, w);
    let x = change(v); println!("{:?} {:?}", v, x);
    let q = Q { a: [1, 2, 3, 4], n: 1 }; let mut r = q; r.a[1] = 50; println!("{:?} {:?} {}", q, r, q == r);
    let mut s = S { rows: [[1, 2], [3, 4]], names: ["a".to_string(), "b".to_string()] };
    let row = s.rows[0]; s.rows[0][1] = 20; let all = s.rows; s.rows[1] = row; println!("{:?} {:?} {:?} {:?}", row, all, s.rows, s.names);
    println!("{:?}", twice(["x", "y"]));
    let mut t = (v, 1); let u = t; t.0[2] = 0; println!("{:?} {:?} {:?}", t, u, v);
    let mut c = 0; let mut f = move || { v[1] += 1; c += v[1]; c }; println!("{} {}", f(), f()); println!("{:?} {}", v, c);
    let mut grid = [[0u8; 3]; 2]; let empty = grid; for r in 0..2 { for k in 0..3 { grid[r][k] = (r * 3 + k) as u8; } } println!("{:?} {:?}", grid, empty);
    for i in 0..2 { let mut z = v; z[0] += i; println!("{:?} {:?}", z, v); }
    let list = vec![v, w]; let first = list[0]; let mut l2 = list.clone(); l2[0][0] = 100; println!("{:?} {:?} {:?}", first, list, l2);
    let b = &v; let mut d = *b; d[0] = -1; println!("{:?} {:?} {:?}", b, d, v);
    let names = ["p".to_string(), "q".to_string()]; let moved = names; println!("{:?}", moved);
    let o: Option<[u8; 2]> = Some([1, 2]); let p = o; println!("{:?} {:?} {:?}", o.map(|a| a[0]), p.unwrap(), o);
}
