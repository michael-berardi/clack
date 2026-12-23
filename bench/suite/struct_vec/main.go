package main

import "fmt"

type P struct{ a, b, c int64 }

func main() {
	n := 10000000
	var total int64
	for r := 0; r < 3; r++ {
		var v []P
		for i := 0; i < n; i++ {
			v = append(v, P{int64(i), int64(i) * 2, int64(i % 7)})
		}
		for i := 0; i < n; i++ {
			v[i].b = v[i].a + v[i].c
			v[i].c++
		}
		for i := 0; i < n; i++ {
			total += v[i].a + v[i].b + v[i].c
		}
	}
	fmt.Printf("total=%d\n", total)
}
