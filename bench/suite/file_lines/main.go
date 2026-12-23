package main

import (
	"fmt"
	"os"
	"strconv"
	"strings"
)

func main() {
	var sb strings.Builder
	for i := 0; i < 1060000; i++ {
		if i > 0 {
			sb.WriteByte('\n')
		}
		sb.WriteString("line " + strconv.Itoa(i) + " payload-abcdefghijklmnopqrstuvwxyz")
	}
	text := sb.String()
	wrote := len(text)
	if err := os.WriteFile("lines.tmp", []byte(text), 0o644); err != nil {
		panic(err)
	}
	data, err := os.ReadFile("lines.tmp")
	if err != nil {
		panic(err)
	}
	back := string(data)
	lines := strings.Split(back, "\n")
	var total int64
	for l := 0; l < len(lines); l++ {
		total += int64(len(lines[l]))
	}
	os.Remove("lines.tmp")
	fmt.Printf("wrote=%d lines=%d sum=%d\n", wrote, len(lines), total)
}
