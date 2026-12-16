package icode

import (
	"fmt"
	"math/bits"
	"strings"
)

type slot struct {
	words []string
	bits  int
	what  string
}

var numbers = []string{"two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven", "twelve",
	"thirteen", "fourteen", "fifteen", "sixteen", "seventeen"}

var fillers = map[string]bool{"in": true, "the": true, "with": true, "and": true, "a": true, "an": true}

var slots = makeSlots()

const unitWords = 9

func makeSlots() []slot {
	data, err := files.ReadFile("words.txt")
	if err != nil {
		panic(err)
	}
	sizes := []int{64, 32, 32, 128, 128, 64, 128}
	var groups [][]string
	for _, part := range strings.Split(strings.TrimSpace(string(data)), "\n\n") {
		groups = append(groups, strings.Fields(part))
	}
	if len(groups) != len(sizes) {
		panic("words.txt must have 7 word groups")
	}
	seen := map[string]bool{}
	for i, g := range groups {
		if len(g) != sizes[i] {
			panic(fmt.Sprintf("words.txt group %d has %d words, not %d", i+1, len(g), sizes[i]))
		}
		for _, w := range g {
			if seen[w] || fillers[w] {
				panic(fmt.Sprintf("words.txt: %q is used twice", w))
			}
			seen[w] = true
		}
	}
	mk := func(words []string, what string) slot {
		return slot{words, bits.Len(uint(len(words))) - 1, what}
	}
	return []slot{
		mk(numbers, "a number"),
		mk(groups[0], "a word for the hats"),
		mk(groups[1], "a color"),
		mk(groups[2], "a kind of hat"),
		mk(groups[3], "something the hats do"),
		mk(groups[4], "a place"),
		mk(numbers, "a number"),
		mk(groups[5], "a word for the animals"),
		mk(groups[6], "animals"),
	}
}

func validWordCount(n int) bool {
	r := n % unitWords
	return n > 0 && (r == 0 || r == 5 || r == 6)
}

func bitsFor(words int) int {
	n := 0
	for i := 0; i < words; i++ {
		n += slots[i%unitWords].bits
	}
	return n
}

func wordsFor(payload int) int {
	for w := 1; ; w++ {
		if validWordCount(w) && bitsFor(w) >= payload {
			return w
		}
	}
}

func render(idx []int) string {
	var b strings.Builder
	for i, d := range idx {
		pos := i % unitWords
		switch {
		case i == 0:
		case pos == 0:
			b.WriteString(", and ")
		case pos == 5:
			b.WriteString(" in the ")
		case pos == 6:
			b.WriteString(" with ")
		default:
			b.WriteByte(' ')
		}
		b.WriteString(slots[pos].words[d])
	}
	s := b.String()
	return strings.ToUpper(s[:1]) + s[1:] + "."
}

func matchWord(s slot, t string) int {
	for i, w := range s.words {
		if w == t {
			return i
		}
	}
	for cut := 1; cut <= 2; cut++ {
		if len(t) > cut+2 && strings.HasSuffix(t, "s") {
			for i, w := range s.words {
				if w == t[:len(t)-cut] {
					return i
				}
			}
		}
	}
	hit := -1
	if len(t) >= 3 {
		for i, w := range s.words {
			if strings.HasPrefix(w, t) {
				if hit != -1 {
					return -1
				}
				hit = i
			}
		}
	}
	return hit
}

func tokenize(text string) [][]string {
	text = strings.ToLower(text)
	var sentences [][]string
	var cur []string
	var word strings.Builder
	flush := func() {
		if word.Len() > 0 {
			if w := word.String(); !fillers[w] {
				cur = append(cur, w)
			}
			word.Reset()
		}
	}
	for _, r := range text {
		switch {
		case r >= 'a' && r <= 'z':
			word.WriteRune(r)
		case r == '.' || r == '!' || r == '?':
			flush()
			if len(cur) > 0 {
				sentences = append(sentences, cur)
				cur = nil
			}
		default:
			flush()
		}
	}
	flush()
	if len(cur) > 0 {
		sentences = append(sentences, cur)
	}
	return sentences
}
