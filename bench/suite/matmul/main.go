package main

import "fmt"

func main() {
	n := 800
	a := make([]float64, 0, n * n)
	b := make([]float64, 0, n * n)
	c := make([]float64, 0, n * n)
	for i := 0; i < n; i++ {
		for j := 0; j < n; j++ {
			a = append(a, float64((i+2*j)%7))
			b = append(b, float64((3*i+j)%5))
			c = append(c, 0.0)
		}
	}
	for i := 0; i < n; i++ {
		for k := 0; k < n; k++ {
			aik := a[i*n+k]
			for j := 0; j < n; j++ {
				c[i*n+j] += aik * b[k*n+j]
			}
		}
	}
	sum, tr := 0.0, 0.0
	for i := 0; i < n; i++ {
		tr += c[i*n+i]
		for j := 0; j < n; j++ {
			sum += c[i*n+j]
		}
	}
	fmt.Printf("sum=%.1f trace=%.1f\n", sum, tr)
}
