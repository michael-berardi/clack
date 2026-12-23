package main

import (
	"crypto/sha256"
	"fmt"
	"strings"
)

func main() {
	var sb strings.Builder
	for i := 0; i < 1048576; i++ {
		sb.WriteString("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ+/")
	}
	s := sb.String()
	sum := sha256.Sum256([]byte(s))
	fmt.Printf("len=%d sha256=%x\n", len(s), sum)
}
