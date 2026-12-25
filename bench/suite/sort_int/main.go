package main

import (
	"fmt"
	"slices"
)

func main() {
	n := 5000000
	a := make([]int64, 0, n)
	t := make([]int64, 0, n)
	var x int64 = 42
	for i := 0; i < n; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		hi := x
		x = (x*1103515245 + 12345) % 2147483648
		a = append(a, hi*2147483648+x)
		t = append(t, 0)
	}
	slices.Sort(a)
	sorted := true
	var check int64
	for i := 1; i < n; i++ {
		if a[i-1] > a[i] {
			sorted = false
		}
	}
	for i := 0; i < n; i += 1000 {
		check += a[i] % 1000003
	}
	fmt.Printf("sorted=%t first=%d last=%d check=%d\n", sorted, a[0], a[n-1], check)
}
