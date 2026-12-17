#!/bin/sh
set -e
cd "$(dirname "$0")"
quote() {
	sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e 's/?/\\?/g'
}
words() {
	awk -v name="$1" -v want="$2" -v group="$3" '
		BEGIN { g = 1 }
		/^$/ { g++; next }
		g == group { w[n++] = $0 }
		END {
			if (n != want) { print "words.txt group " group " has " n " words, not " want > "/dev/stderr"; exit 1 }
			printf "static const char *const icode_%s[%d] = {\n", name, n
			for (i = 0; i < n; i++) printf "\t\"%s\",\n", w[i]
			print "};\n"
		}' words.txt
}
entries() {
	ident=$(printf '%s' "$1" | tr -- - _)
	printf 'static const icode_entry icode_%s[] = {\n' "$ident"
	quote <"$1.txt" | awk -F '\t' -v file="$1.txt" '
		$0 == "" { next }
		seen[$1]++ { print file ": " $1 " is listed twice" > "/dev/stderr"; exit 1 }
		{ printf "\t{ \"%s\", \"%s\" },\n", $1, $2 == "" ? $1 : $2 }'
	printf '\t{ 0, 0 }\n};\n\n'
}
main() {
	out=${1:-icode_data.h}
	{
		printf '#ifndef ICODE_DATA_H\n#define ICODE_DATA_H\n\n'
		words adjectives 64 1
		words colors 32 2
		words hats 32 3
		words verbs 128 4
		words places 128 5
		words moods 64 6
		words animals 128 7
		for r in timezones keyboards locales browsers os; do
			entries "$r"
		done
		cut -f 1 os.txt | while read -r os; do
			[ -z "$os" ] || entries "os-$os"
		done
		printf 'static const icode_named_registry icode_registries[] = {\n'
		for r in timezones keyboards locales browsers os; do
			printf '\t{ "%s", icode_%s, ICODE_LEN(icode_%s) - 1 },\n' "$r" "$r" "$r"
		done
		cut -f 1 os.txt | while read -r os; do
			ident=$(printf '%s' "$os" | tr -- - _)
			[ -z "$os" ] || printf '\t{ "os-%s", icode_os_%s, ICODE_LEN(icode_os_%s) - 1 },\n' "$os" "$ident" "$ident"
		done
		printf '};\n\n#endif\n'
	} >"$out.tmp"
	mv -f "$out.tmp" "$out"
}
main "$@"; exit
