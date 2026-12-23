package main

import (
	"encoding/json"
	"fmt"
	"strings"
)

func main() {
	var sb strings.Builder
	sb.WriteByte('[')
	for i := 0; i < 95000; i++ {
		if i > 0 {
			sb.WriteByte(',')
		}
		sb.WriteString(fmt.Sprintf("{\"id\":%d,\"name\":\"item%d\",\"tags\":[\"a\",\"b\",\"c\"],\"nested\":{\"x\":%d,\"y\":[1,2,3],\"ok\":true,\"none\":null}}", i, i, i%100))
	}
	sb.WriteByte(']')
	doc := sb.String()
	var v []any
	if err := json.Unmarshal([]byte(doc), &v); err != nil {
		panic(err)
	}
	out, err := json.Marshal(v)
	if err != nil {
		panic(err)
	}
	fmt.Printf("in=%d items=%d out=%d\n", len(doc), len(v), len(out))
}
