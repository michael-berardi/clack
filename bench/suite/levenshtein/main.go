package main

import "fmt"

func gen(seed int64, n int) []byte {
	var out []byte
	x := seed
	for i := 0; i < n; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		out = append(out, byte(97+(x/65536)%4))
	}
	return out
}

func main() {
	n := 10000
	a := gen(1, n)
	b := gen(2, n)
	var prev, cur []int64
	for j := 0; j < n+1; j++ {
		prev = append(prev, int64(j))
		cur = append(cur, 0)
	}
	for i := 1; i < n+1; i++ {
		cur[0] = int64(i)
		for j := 1; j < n+1; j++ {
			var cost int64 = 1
			if a[i-1] == b[j-1] {
				cost = 0
			}
			best := prev[j-1] + cost
			del := prev[j] + 1
			if del < best {
				best = del
			}
			ins := cur[j-1] + 1
			if ins < best {
				best = ins
			}
			cur[j] = best
		}
		for j := 0; j < n+1; j++ {
			prev[j] = cur[j]
		}
	}
	fmt.Printf("distance=%d\n", prev[n])
}
