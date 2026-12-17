#define _POSIX_C_SOURCE 200809L
#define ICODE_IMPLEMENTATION
#include "icode_json.h"

#include <stdint.h>
#include <stdlib.h>

static void json_of(const icode_settings *s, char *buf, size_t size)
{
	FILE *f = fmemopen(buf, size, "w");
	if (!f)
		abort();
	icode_json_write(f, s, 0);
	fclose(f);
}

static void again(const icode_settings *s)
{
	static char out[8192], msg[2048], a[4096], b[4096];
	icode_settings d;
	if (icode_encode(s, out, sizeof out, msg, sizeof msg) != ICODE_OK)
		abort();
	if (icode_decode(out, &d, msg, sizeof msg) != ICODE_OK || *msg)
		abort();
	json_of(s, a, sizeof a);
	json_of(&d, b, sizeof b);
	if (strcmp(a, b))
		abort();
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static icode_json j;
	char msg[2048], *text = malloc(size + 1);
	icode_settings s;
	if (!text)
		return 0;
	memcpy(text, data, size);
	text[size] = 0;
	if (icode_decode(text, &s, msg, sizeof msg) == ICODE_OK)
		again(&s);
	if (icode_json_read(text, size, &j, msg, sizeof msg) == 0) {
		char out[8192];
		if (icode_encode(&j.s, out, sizeof out, msg, sizeof msg) == ICODE_OK) {
			if (icode_decode(out, &s, msg, sizeof msg) != ICODE_OK)
				abort();
			again(&s);
		}
	}
	free(text);
	return 0;
}
