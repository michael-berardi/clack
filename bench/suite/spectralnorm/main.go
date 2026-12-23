package main

import (
	"fmt"
	"math"
)

func evalA(i, j int) float64 {
	ij := i + j
	return 1.0 / float64(ij*(ij+1)/2+i+1)
}

func mulAv(v, out []float64, n int) {
	for i := 0; i < n; i++ {
		sum := 0.0
		for j := 0; j < n; j++ {
			sum += evalA(i, j) * v[j]
		}
		out[i] = sum
	}
}

func mulAtv(v, out []float64, n int) {
	for i := 0; i < n; i++ {
		sum := 0.0
		for j := 0; j < n; j++ {
			sum += evalA(j, i) * v[j]
		}
		out[i] = sum
	}
}

func mulAtav(v, out, tmp []float64, n int) {
	mulAv(v, tmp, n)
	mulAtv(tmp, out, n)
}

func main() {
	n := 3000
	var u, v, tmp []float64
	for i := 0; i < n; i++ {
		u = append(u, 1.0)
		v = append(v, 0.0)
		tmp = append(tmp, 0.0)
	}
	for k := 0; k < 10; k++ {
		mulAtav(u, v, tmp, n)
		mulAtav(v, u, tmp, n)
	}
	vbv, vv := 0.0, 0.0
	for i := 0; i < n; i++ {
		vbv += u[i] * v[i]
		vv += v[i] * v[i]
	}
	fmt.Printf("%.9f\n", math.Sqrt(vbv/vv))
}
