package main

import (
	"fmt"
	"strconv"
)

func less(keys []string, x, y int64) bool {
	return keys[x] < keys[y]
}

func insertion(keys []string, a []int64, lo, hi int) {
	for i := lo + 1; i < hi; i++ {
		x := a[i]
		j := i
		for j > lo && less(keys, x, a[j-1]) {
			a[j] = a[j-1]
			j--
		}
		a[j] = x
	}
}

func msort(keys []string, a, t []int64, lo, hi int) {
	if hi-lo <= 16 {
		insertion(keys, a, lo, hi)
		return
	}
	mid := lo + (hi-lo)/2
	msort(keys, a, t, lo, mid)
	msort(keys, a, t, mid, hi)
	if !less(keys, a[mid], a[mid-1]) {
		return
	}
	for i := lo; i < hi; i++ {
		t[i] = a[i]
	}
	i, j, k := lo, mid, lo
	for i < mid && j < hi {
		if less(keys, t[j], t[i]) {
			a[k] = t[j]
			j++
		} else {
			a[k] = t[i]
			i++
		}
		k++
	}
	for i < mid {
		a[k] = t[i]
		i++
		k++
	}
	for j < hi {
		a[k] = t[j]
		j++
		k++
	}
}

func main() {
	n := 500000
	keys := make([]string, 0, n)
	a := make([]int64, 0, n)
	t := make([]int64, 0, n)
	var x int64 = 7
	for i := 0; i < n; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		keys = append(keys, "k"+strconv.FormatInt(x, 10))
		a = append(a, int64(i))
		t = append(t, 0)
	}
	msort(keys, a, t, 0, n)
	sorted := true
	var check int64
	for i := 1; i < n; i++ {
		if keys[a[i]] < keys[a[i-1]] {
			sorted = false
		}
	}
	for i := 0; i < n; i += 1000 {
		check += int64(len(keys[a[i]])) * int64(i%97)
	}
	fmt.Printf("sorted=%t first=%s last=%s check=%d\n", sorted, keys[a[0]], keys[a[n-1]], check)
}
