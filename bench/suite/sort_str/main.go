package main

import (
	"fmt"
	"slices"
	"strconv"
)

func main() {
	n := 500000
	keys := make([]string, 0, n)
	var x int64 = 7
	for i := 0; i < n; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		keys = append(keys, "k"+strconv.FormatInt(x, 10))
	}
	slices.Sort(keys)
	sorted := true
	var check int64
	for i := 1; i < n; i++ {
		if keys[i] < keys[i-1] {
			sorted = false
		}
	}
	for i := 0; i < n; i += 1000 {
		check += int64(len(keys[i])) * int64(i%97)
	}
	fmt.Printf("sorted=%t first=%s last=%s check=%d\n", sorted, keys[0], keys[n-1], check)
}
