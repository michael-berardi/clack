package main

import "fmt"

func restore(input, rows, out []uint64, pos []int) {
	side := len(pos)
	for i := range pos {
		pos[i] = 0
	}
	for _, px := range input {
		pos[px>>34]++
	}
	at := 0
	for i := range pos {
		size := pos[i]
		pos[i] = at
		at += size
	}
	for _, px := range input {
		k := px >> 34
		rows[pos[k]] = px
		pos[k]++
	}
	for start := 0; start < len(rows); start += side {
		row := rows[start : start+side]
		for i := range pos {
			pos[i] = 0
		}
		for _, px := range row {
			pos[(px>>24)&1023]++
		}
		at = start
		for i := range pos {
			size := pos[i]
			pos[i] = at
			at += size
		}
		for _, px := range row {
			k := (px >> 24) & 1023
			out[pos[k]] = px
			pos[k]++
		}
	}
}

func main() {
	side := 1000
	n := side * side
	input := make([]uint64, n)
	for i := range input {
		input[i] = uint64(i/side)*17179869184 + uint64(i%side)*16777216 + (uint64(i)*7919)%16777216
	}
	x := uint64(42)
	for i := n - 1; i > 0; i-- {
		x = (x*1103515245 + 12345) % 2147483648
		j := int(x % uint64(i+1))
		input[i], input[j] = input[j], input[i]
	}
	rows := make([]uint64, n)
	out := make([]uint64, n)
	pos := make([]int, side)
	check := uint64(0)
	for round := 0; round < 60; round++ {
		restore(input, rows, out, pos)
		check += out[round*1000+7] % 16777216
	}
	sorted := true
	for i := 1; i < n; i++ {
		if out[i-1] >= out[i] {
			sorted = false
		}
	}
	fmt.Printf("sorted=%t check=%d\n", sorted, check)
}
