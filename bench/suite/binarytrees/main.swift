struct Node { var left: Int64; var right: Int64 }

func build(_ arena: inout [Node], _ depth: Int64) -> Int64 {
    let idx = Int64(arena.count)
    arena.append(Node(left: -1, right: -1))
    if depth > 0 {
        let l = build(&arena, depth - 1)
        let r = build(&arena, depth - 1)
        arena[Int(idx)].left = l
        arena[Int(idx)].right = r
    }
    return idx
}

func check(_ arena: [Node], _ idx: Int64) -> Int64 {
    let left = arena[Int(idx)].left
    if left < 0 {
        return 1
    }
    return 1 + check(arena, left) + check(arena, arena[Int(idx)].right)
}

let maxDepth: Int64 = 18
var arena: [Node] = []
let stretch = build(&arena, maxDepth + 1)
print("stretch tree of depth \(maxDepth + 1)\t check: \(check(arena, stretch))")
arena.removeAll(keepingCapacity: true)
var longArena: [Node] = []
let longLived = build(&longArena, maxDepth)
var d: Int64 = 4
while d <= maxDepth {
    let iterations: Int64 = 1 << (maxDepth - d + 4)
    var total: Int64 = 0
    for _ in 0..<iterations {
        arena.removeAll(keepingCapacity: true)
        let t = build(&arena, d)
        total += check(arena, t)
    }
    print("\(iterations)\t trees of depth \(d)\t check: \(total)")
    d += 2
}
print("long lived tree of depth \(maxDepth)\t check: \(check(longArena, longLived))")
