package main

import "fmt"

func main() {
	n := 10
	var perm1, perm, count []int64
	for i := 0; i < n; i++ {
		perm1 = append(perm1, int64(i))
		perm = append(perm, 0)
		count = append(count, 0)
	}
	var maxFlips, checksum, permCount int64
	r := n
	for {
		for r != 1 {
			count[r-1] = int64(r)
			r--
		}
		for i := 0; i < n; i++ {
			perm[i] = perm1[i]
		}
		var flips int64
		k := perm[0]
		for k != 0 {
			lo, hi := 0, int(k)
			for lo < hi {
				perm[lo], perm[hi] = perm[hi], perm[lo]
				lo++
				hi--
			}
			flips++
			k = perm[0]
		}
		if flips > maxFlips {
			maxFlips = flips
		}
		if permCount%2 == 0 {
			checksum += flips
		} else {
			checksum -= flips
		}
		for {
			if r == n {
				fmt.Println(checksum)
				fmt.Printf("Pfannkuchen(%d) = %d\n", n, maxFlips)
				return
			}
			p0 := perm1[0]
			for i := 0; i < r; i++ {
				perm1[i] = perm1[i+1]
			}
			perm1[r] = p0
			count[r]--
			if count[r] > 0 {
				break
			}
			r++
		}
		permCount++
	}
}
