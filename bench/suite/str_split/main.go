package main

import (
	"fmt"
	"strconv"
	"strings"
)

func main() {
	var sb strings.Builder
	for i := 0; i < 340000; i++ {
		if i > 0 {
			sb.WriteByte('\n')
		}
		for w := 0; w < 10; w++ {
			if w > 0 {
				sb.WriteByte(' ')
			}
			sb.WriteString("wd" + strconv.Itoa((i*10+w)%977))
		}
	}
	text := sb.String()
	lines := strings.Split(text, "\n")
	var words, bytes int64
	for l := 0; l < len(lines); l++ {
		parts := strings.Split(lines[l], " ")
		words += int64(len(parts))
		for p := 0; p < len(parts); p++ {
			bytes += int64(len(parts[p]))
		}
	}
	fmt.Printf("text=%d lines=%d words=%d bytes=%d\n", len(text), len(lines), words, bytes)
}
