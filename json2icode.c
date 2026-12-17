#define ICODE_IMPLEMENTATION
#include "icode_json.h"

#include <stdlib.h>

static const char usage[] = "Usage: json2icode [FILE]\n"
			    "\n"
			    "Makes an ICODE, an installation code made of sentences about hats, from\n"
			    "JSON settings as printed by icode2json. The JSON is read from standard\n"
			    "input when no file is given, or when FILE is -.\n";

int main(int argc, char **argv)
{
	static icode_json j;
	static char data[1 << 16], out[8192];
	char msg[512];
	FILE *f = stdin;
	size_t n;
	if (argc > 2 || (argc == 2 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")))) {
		fputs(usage, argc > 2 ? stderr : stdout);
		return argc > 2;
	}
	if (argc == 2 && strcmp(argv[1], "-") && !(f = fopen(argv[1], "rb"))) {
		perror("json2icode");
		return 1;
	}
	n = fread(data, 1, sizeof data, f);
	if (ferror(f) || n == sizeof data) {
		fprintf(stderr, "json2icode: the JSON could not be read, or is too long\n");
		return 1;
	}
	if (f != stdin)
		fclose(f);
	if (icode_json_read(data, n, &j, msg, sizeof msg) || icode_encode(&j.s, out, sizeof out, msg, sizeof msg) != ICODE_OK) {
		fprintf(stderr, "json2icode: %s\n", msg);
		return 1;
	}
	puts(out);
	return ferror(stdout) || fflush(stdout) ? 1 : 0;
}
