package main

import "fmt"

type Node struct{ left, right int64 }

func build(arena *[]Node, depth int64) int64 {
	idx := int64(len(*arena))
	*arena = append(*arena, Node{-1, -1})
	if depth > 0 {
		l := build(arena, depth-1)
		r := build(arena, depth-1)
		(*arena)[idx].left = l
		(*arena)[idx].right = r
	}
	return idx
}

func check(arena []Node, idx int64) int64 {
	left := arena[idx].left
	if left < 0 {
		return 1
	}
	return 1 + check(arena, left) + check(arena, arena[idx].right)
}

func main() {
	var maxDepth int64 = 18
	var arena []Node
	stretch := build(&arena, maxDepth+1)
	fmt.Printf("stretch tree of depth %d\t check: %d\n", maxDepth+1, check(arena, stretch))
	arena = arena[:0]
	var longArena []Node
	longLived := build(&longArena, maxDepth)
	for d := int64(4); d <= maxDepth; d += 2 {
		iterations := int64(1) << (maxDepth - d + 4)
		var total int64
		for i := int64(0); i < iterations; i++ {
			arena = arena[:0]
			t := build(&arena, d)
			total += check(arena, t)
		}
		fmt.Printf("%d\t trees of depth %d\t check: %d\n", iterations, d, total)
	}
	fmt.Printf("long lived tree of depth %d\t check: %d\n", maxDepth, check(longArena, longLived))
}
