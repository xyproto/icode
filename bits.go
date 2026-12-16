package icode

import (
	"errors"
	"strings"
	"unicode/utf8"
)

const (
	tableLower = "abcdefghijklmnopqrstuvwxyz .-_!@"
	tableDigit = "0123456789#$%&*+"
	tableUpper = "ABCDEFGHIJKLMNOPQRSTUVWXYZ?/=,:'"
)

var errShort = errors.New("The code ends too early.")

type bitWriter struct {
	bits []byte
}

func (w *bitWriter) put(v uint64, n int) {
	for i := n - 1; i >= 0; i-- {
		w.bits = append(w.bits, byte(v>>uint(i))&1)
	}
}

func (w *bitWriter) varint(v uint64) {
	for {
		g := v & 7
		v >>= 3
		if v == 0 {
			w.put(g, 4)
			return
		}
		w.put(8|g, 4)
	}
}

func (w *bitWriter) str(s string) {
	w.varint(uint64(len(s)))
	for i := 0; i < len(s); i++ {
		c := s[i]
		switch {
		case strings.IndexByte(tableLower, c) >= 0:
			w.put(0, 1)
			w.put(uint64(strings.IndexByte(tableLower, c)), 5)
		case strings.IndexByte(tableDigit, c) >= 0:
			w.put(2, 2)
			w.put(uint64(strings.IndexByte(tableDigit, c)), 4)
		case strings.IndexByte(tableUpper, c) >= 0:
			w.put(6, 3)
			w.put(uint64(strings.IndexByte(tableUpper, c)), 5)
		default:
			w.put(7, 3)
			w.put(uint64(c), 8)
		}
	}
}

type bitReader struct {
	bits []byte
	pos  int
}

func (r *bitReader) left() int {
	return len(r.bits) - r.pos
}

func (r *bitReader) get(n int) (uint64, error) {
	if r.left() < n {
		return 0, errShort
	}
	var v uint64
	for i := 0; i < n; i++ {
		v = v<<1 | uint64(r.bits[r.pos])
		r.pos++
	}
	return v, nil
}

func (r *bitReader) varint() (uint64, error) {
	var v uint64
	for shift := 0; ; shift += 3 {
		g, err := r.get(4)
		if err != nil {
			return 0, err
		}
		if shift > 60 {
			return 0, errors.New("A number in the code is too large.")
		}
		v |= (g & 7) << uint(shift)
		if g&8 == 0 {
			if g == 0 && shift > 0 {
				return 0, errors.New("A number in the code is not written the shortest way.")
			}
			return v, nil
		}
	}
}

func (r *bitReader) str(max int) (string, error) {
	n, err := r.varint()
	if err != nil {
		return "", err
	}
	if n > uint64(max) {
		return "", errors.New("A text in the code is too long.")
	}
	b := make([]byte, 0, n)
	for i := uint64(0); i < n; i++ {
		var c byte
		if bit, err := r.get(1); err != nil {
			return "", err
		} else if bit == 0 {
			v, err := r.get(5)
			if err != nil {
				return "", err
			}
			c = tableLower[v]
		} else if bit, err = r.get(1); err != nil {
			return "", err
		} else if bit == 0 {
			v, err := r.get(4)
			if err != nil {
				return "", err
			}
			c = tableDigit[v]
		} else if bit, err = r.get(1); err != nil {
			return "", err
		} else if bit == 0 {
			v, err := r.get(5)
			if err != nil {
				return "", err
			}
			c = tableUpper[v]
		} else {
			v, err := r.get(8)
			if err != nil {
				return "", err
			}
			c = byte(v)
			if strings.IndexByte(tableLower+tableDigit+tableUpper, c) >= 0 {
				return "", errors.New("A text in the code is not written the shortest way.")
			}
		}
		b = append(b, c)
	}
	if !utf8.Valid(b) {
		return "", errors.New("A text in the code is not valid UTF-8.")
	}
	return string(b), nil
}

const golden = 0x9e3779b97f4a7c15

func mix(x uint64) uint64 {
	x += golden
	x = (x ^ x>>30) * 0xbf58476d1ce4e5b9
	x = (x ^ x>>27) * 0x94d049bb133111eb
	return x ^ x>>31
}

func pack(bits []byte) []byte {
	out := make([]byte, (len(bits)+7)/8)
	for i, b := range bits {
		out[i/8] |= b << uint(7-i%8)
	}
	return out
}

func checksum(body []byte, total int) uint64 {
	h := uint64(0xcbf29ce484222325)
	for _, b := range pack(body) {
		h = (h ^ uint64(b)) * 0x100000001b3
	}
	return mix(h^uint64(total)) >> (64 - checkBits)
}

func whiten(body []byte, check uint64) {
	var k uint64
	for i := range body {
		if i%64 == 0 {
			k = mix(check<<32 | uint64(i/64))
		}
		body[i] ^= byte(k>>uint(63-i%64)) & 1
	}
}
