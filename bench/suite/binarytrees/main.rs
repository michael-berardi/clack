struct Node { left: i64, right: i64 }

fn build(arena: &mut Vec<Node>, depth: i64) -> i64 {
    let idx = arena.len() as i64;
    arena.push(Node { left: -1, right: -1 });
    if depth > 0 {
        let l = build(arena, depth - 1);
        let r = build(arena, depth - 1);
        arena[idx as usize].left = l;
        arena[idx as usize].right = r;
    }
    idx
}

fn check(arena: &Vec<Node>, idx: i64) -> i64 {
    let left = arena[idx as usize].left;
    if left < 0 {
        1
    } else {
        1 + check(arena, left) + check(arena, arena[idx as usize].right)
    }
}

fn main() {
    let max_depth: i64 = 18;
    let mut arena: Vec<Node> = Vec::new();
    let stretch = build(&mut arena, max_depth + 1);
    println!("stretch tree of depth {}\t check: {}", max_depth + 1, check(&arena, stretch));
    arena.clear();
    let mut long_arena: Vec<Node> = Vec::new();
    let long_lived = build(&mut long_arena, max_depth);
    let mut d: i64 = 4;
    while d <= max_depth {
        let iterations: i64 = 1 << (max_depth - d + 4);
        let mut total: i64 = 0;
        for _ in 0..iterations {
            arena.clear();
            let t = build(&mut arena, d);
            total += check(&arena, t);
        }
        println!("{}\t trees of depth {}\t check: {}", iterations, d, total);
        d += 2;
    }
    println!("long lived tree of depth {}\t check: {}", max_depth, check(&long_arena, long_lived));
}
