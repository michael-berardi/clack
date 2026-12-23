package main

import (
	"fmt"
	"strconv"
)

func keyOf(i int64) string {
	return strconv.FormatInt((i*1000003)%4294967291, 10)
}

func main() {
	var n int64 = 2000000
	m := make(map[string]int64)
	for i := int64(0); i < n; i++ {
		m[keyOf(i)] = i
	}
	var hits, sum int64
	for i := int64(0); i < n; i++ {
		k := keyOf(i + 1000000)
		if v, ok := m[k]; ok {
			hits++
			sum += v
		}
	}
	fmt.Printf("len=%d hits=%d sum=%d\n", len(m), hits, sum)
}
