package main

import "fmt"

func main() {
	n := 60000000
	isPrime := make([]bool, 0, n + 1)
	for i := 0; i < n+1; i++ {
		isPrime = append(isPrime, true)
	}
	isPrime[0] = false
	isPrime[1] = false
	for i := 2; i*i <= n; i++ {
		if isPrime[i] {
			for j := i * i; j <= n; j += i {
				isPrime[j] = false
			}
		}
	}
	count := 0
	for k := 0; k < n+1; k++ {
		if isPrime[k] {
			count++
		}
	}
	fmt.Printf("primes=%d\n", count)
}
