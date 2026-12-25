package main

import "fmt"

func insertion(a []int64, lo, hi int) {
	for i := lo + 1; i < hi; i++ {
		x := a[i]
		j := i
		for j > lo && a[j-1] > x {
			a[j] = a[j-1]
			j--
		}
		a[j] = x
	}
}

func msort(a, t []int64, lo, hi int) {
	if hi-lo <= 16 {
		insertion(a, lo, hi)
		return
	}
	mid := lo + (hi-lo)/2
	msort(a, t, lo, mid)
	msort(a, t, mid, hi)
	if a[mid-1] <= a[mid] {
		return
	}
	for i := lo; i < hi; i++ {
		t[i] = a[i]
	}
	i, j, k := lo, mid, lo
	for i < mid && j < hi {
		if t[j] < t[i] {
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
	n := 5000000
	a := make([]int64, 0, n)
	t := make([]int64, 0, n)
	var x int64 = 42
	for i := 0; i < n; i++ {
		x = (x*1103515245 + 12345) % 2147483648
		hi := x
		x = (x*1103515245 + 12345) % 2147483648
		a = append(a, hi*2147483648+x)
		t = append(t, 0)
	}
	msort(a, t, 0, n)
	sorted := true
	var check int64
	for i := 1; i < n; i++ {
		if a[i-1] > a[i] {
			sorted = false
		}
	}
	for i := 0; i < n; i += 1000 {
		check += a[i] % 1000003
	}
	fmt.Printf("sorted=%t first=%d last=%d check=%d\n", sorted, a[0], a[n-1], check)
}
