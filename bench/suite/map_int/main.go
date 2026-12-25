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
	var k []byte
	for i := int64(0); i < n; i++ {
		k = strconv.AppendInt(k[:0], ((i+1000000)*1000003)%4294967291, 10)
		if v, ok := m[string(k)]; ok {
			hits++
			sum += v
		}
	}
	fmt.Printf("len=%d hits=%d sum=%d\n", len(m), hits, sum)
}
