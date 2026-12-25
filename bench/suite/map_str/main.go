package main

import (
	"fmt"
	"strconv"
)

func main() {
	var n int64 = 500000
	m := make(map[string]int64)
	for i := int64(0); i < n; i++ {
		w := "word" + strconv.FormatInt((i*7919)%250007, 10)
		m[w]++
	}
	var weighted, maxc int64
	for k, c := range m {
		weighted += c * int64(len(k))
		if c > maxc {
			maxc = c
		}
	}
	fmt.Printf("distinct=%d weighted=%d max=%d\n", len(m), weighted, maxc)
}
