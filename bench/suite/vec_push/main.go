package main

import "fmt"

func main() {
	var total int64
	for round := 0; round < 10; round++ {
		var v []int64
		for i := int64(0); i < 10000000; i++ {
			v = append(v, i)
		}
		total += v[len(v)-1] + int64(len(v))
	}
	fmt.Printf("total=%d\n", total)
}
