package main

import "fmt"

func main() {
	var n int64 = 1000
	nf := 1000.0
	var inside int64
	for py := int64(0); py < n; py++ {
		ci := 2.0*float64(py)/nf - 1.0
		for px := int64(0); px < n; px++ {
			cr := 2.0*float64(px)/nf - 1.5
			zr, zi := 0.0, 0.0
			var i int64
			for i < 200 && zr*zr+zi*zi <= 4.0 {
				t := zr*zr - zi*zi + cr
				zi = 2.0*zr*zi + ci
				zr = t
				i++
			}
			if i == 200 {
				inside++
			}
		}
	}
	fmt.Printf("inside=%d\n", inside)
}
