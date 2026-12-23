package main

import (
	"fmt"
	"strings"
)

func main() {
	totalLen := 0
	var count int64
	for r := 0; r < 5; r++ {
		var sb strings.Builder
		for i := 0; i < 5000000; i++ {
			sb.WriteString("0123456789")
		}
		s := sb.String()
		for i := 0; i < len(s); i++ {
			if s[i] == 55 {
				count++
			}
		}
		totalLen += len(s)
	}
	fmt.Printf("len=%d sevens=%d\n", totalLen, count)
}
