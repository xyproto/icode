#define _POSIX_C_SOURCE 200809L
#define ICODE_IMPLEMENTATION
#include "icode_json.h"

#include <stdlib.h>
#include <time.h>

static int failures;

#define FAIL(...)                                     \
	do {                                          \
		fprintf(stderr, "FAIL line %d: ", line); \
		fprintf(stderr, __VA_ARGS__);         \
		fputc('\n', stderr);                  \
		failures++;                           \
	} while (0)

static char *json_of(const icode_settings *s)
{
	static char buf[4096];
	FILE *f = fmemopen(buf, sizeof buf, "w");
	if (!f)
		exit(3);
	icode_json_write(f, s, 0);
	fclose(f);
	buf[strcspn(buf, "\n")] = 0;
	return buf;
}

static int same(const icode_settings *a, const icode_settings *b)
{
	char x[4096];
	strcpy(x, json_of(a));
	return !strcmp(x, json_of(b));
}

static double seconds(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

typedef struct {
	char json[4096], code[16384], decoded[4096], error[1024], warnings[2048];
	int status, has_json, has_code, has_decoded, has_error, has_status;
} record;

static void run_record(const record *r, int line)
{
	static icode_json j;
	icode_settings s;
	char msg[2048], out[8192];
	double t0 = seconds();
	if (r->has_json) {
		int rc = icode_json_read(r->json, strlen(r->json), &j, msg, sizeof msg);
		if (!rc)
			rc = icode_encode(&j.s, out, sizeof out, msg, sizeof msg);
		if (r->has_error && !r->has_code) {
			if (rc == ICODE_OK)
				FAIL("%s was accepted", r->json);
			else if (strcmp(msg, r->error))
				FAIL("%s: got “%s”, want “%s”", r->json, msg, r->error);
			return;
		}
		if (rc != ICODE_OK)
			FAIL("%s: %s", r->json, msg);
		else if (r->has_code && strcmp(out, r->code))
			FAIL("%s:\n got %s\nwant %s", r->json, out, r->code);
	}
	if (!r->has_code)
		return;
	{
		int rc = icode_decode(r->code, &s, msg, sizeof msg);
		const char *want = r->has_decoded ? r->decoded : r->json;
		if (r->has_error) {
			if (rc == ICODE_OK || rc != r->status || strcmp(msg, r->error))
				FAIL("%.60s: got %d “%s”, want %d “%s”", r->code, rc, msg, r->status, r->error);
		} else if (rc != ICODE_OK)
			FAIL("%.60s: %s", r->code, msg);
		else {
			if (strcmp(json_of(&s), want))
				FAIL("%.60s:\n got %s\nwant %s", r->code, json_of(&s), want);
			if (strcmp(msg, r->warnings))
				FAIL("%.60s: warnings\n got “%s”\nwant “%s”", r->code, msg, r->warnings);
			if (icode_encode(&s, out, sizeof out, msg, sizeof msg) != ICODE_OK)
				FAIL("%.60s decodes to settings that do not encode: %s", r->code, msg);
		}
	}
	if (seconds() - t0 > 1.0)
		FAIL("took %.2f s", seconds() - t0);
}

static int vectors(const char *path)
{
	static record r;
	static char buf[65536];
	FILE *f = fopen(path, "r");
	int line = 0, start = 0, n = 0, any = 0;
	if (!f) {
		perror(path);
		return -1;
	}
	memset(&r, 0, sizeof r);
	for (;;) {
		char *v, *got = fgets(buf, sizeof buf, f);
		line++;
		if (got) {
			buf[strcspn(buf, "\n")] = 0;
			if (buf[0] == '#')
				continue;
		}
		if (!got || !buf[0]) {
			if (any) {
				run_record(&r, start);
				n++;
			}
			memset(&r, 0, sizeof r);
			any = 0;
			if (!got)
				break;
			continue;
		}
		if (!any)
			start = line;
		any = 1;
		v = strchr(buf, ' ');
		v = v ? v + 1 : buf + strlen(buf);
		if (!strncmp(buf, "json ", 5)) {
			snprintf(r.json, sizeof r.json, "%s", v);
			r.has_json = 1;
		} else if (!strncmp(buf, "code", 4)) {
			snprintf(r.code, sizeof r.code, "%s", v);
			r.has_code = 1;
		} else if (!strncmp(buf, "decoded ", 8)) {
			snprintf(r.decoded, sizeof r.decoded, "%s", v);
			r.has_decoded = 1;
		} else if (!strncmp(buf, "error ", 6)) {
			snprintf(r.error, sizeof r.error, "%s", v);
			r.has_error = 1;
		} else if (!strncmp(buf, "status ", 7)) {
			r.status = atoi(v);
			r.has_status = 1;
		} else if (!strncmp(buf, "warning ", 8)) {
			size_t k = strlen(r.warnings);
			snprintf(r.warnings + k, sizeof r.warnings - k, "%s%s", k ? "\n" : "", v);
		} else {
			FAIL("unknown line: %s", buf);
		}
	}
	fclose(f);
	return n;
}

static uint64_t rng = 0x243f6a8885a308d3ULL;

static unsigned rnd(unsigned n)
{
	rng ^= rng << 13;
	rng ^= rng >> 7;
	rng ^= rng << 17;
	return (unsigned)(rng % n);
}

static const char *pick(const char *registry)
{
	const icode_entry *e;
	size_t n = icode_registry(registry, &e);
	return e[rnd((unsigned)n)].code;
}

static void random_settings(icode_settings *s)
{
	static const char first[] = "abcdefghijklmnopqrstuvwxyz_", rest[] = "abcdefghijklmnopqrstuvwxyz0123456789_-";
	memset(s, 0, sizeof *s);
	if (rnd(4))
		s->timezone = pick("timezones");
	if (rnd(4))
		s->keyboard = pick("keyboards");
	if (rnd(4))
		s->locale = pick("locales");
	if (rnd(2))
		s->formats = rnd(2) ? pick("locales") : s->locale;
	if (rnd(3) == 0) {
		int i, n = 1 + (int)rnd(ICODE_USERNAME_MAX);
		s->username[0] = first[rnd(sizeof first - 1)];
		for (i = 1; i < n; i++)
			s->username[i] = rest[rnd(sizeof rest - 1)];
	}
	s->development = rnd(2);
	if (rnd(2))
		s->browser = pick("browsers");
	if (rnd(2)) {
		s->os = pick("os");
		s->osflags = rnd(1U << icode_os_flags(s->os, NULL));
	}
}

static void canonical(icode_settings *s)
{
	if (!s->formats)
		s->formats = s->locale;
}

static void round_trips(void)
{
	int line = 0, i;
	for (i = 0; i < 20000; i++) {
		icode_settings s, d;
		char out[8192], msg[1024];
		line = i;
		random_settings(&s);
		if (icode_encode(&s, out, sizeof out, msg, sizeof msg) != ICODE_OK) {
			FAIL("random settings %s do not encode: %s", json_of(&s), msg);
			continue;
		}
		if (icode_decode(out, &d, msg, sizeof msg) != ICODE_OK || *msg) {
			FAIL("%s does not decode: %s", out, msg);
			continue;
		}
		canonical(&s);
		if (!same(&s, &d))
			FAIL("round trip of %s gave %s", out, json_of(&d));
	}
}

static int split(char *code, char **words)
{
	int n = 0;
	char *w;
	for (w = strtok(code, " ,."); w; w = strtok(NULL, " ,."))
		if (!icode_is_filler(w, (int)strlen(w)))
			words[n++] = w;
	return n;
}

static void one_word_changed(void)
{
	int line = 0, tries = 0, accepted = 0, i, k;
	for (i = 0; i < 3000; i++) {
		icode_settings s, d;
		char out[8192], msg[1024], *words[ICODE_MAX_WORDS];
		int n;
		random_settings(&s);
		if (icode_encode(&s, out, sizeof out, msg, sizeof msg) != ICODE_OK)
			continue;
		n = split(out, words);
		for (k = 0; k < n; k++) {
			const icode_slot *slot = &icode_slots[k % ICODE_UNIT];
			char text[8192], *keep = words[k];
			int m, len = 0;
			words[k] = (char *)slot->words[(icode_match(slot, &(icode_token){ keep, (int)strlen(keep), 0 }) + 1 + (int)rnd((unsigned)slot->n - 1)) % slot->n];
			for (m = 0; m < n; m++)
				len += snprintf(text + len, sizeof text - (size_t)len, "%s%s", m ? " " : "", words[m]);
			tries++;
			accepted += icode_decode(text, &d, msg, sizeof msg) == ICODE_OK;
			words[k] = keep;
		}
	}
	if (accepted > tries / 1000)
		FAIL("%d of %d codes with one word changed were accepted", accepted, tries);
	printf("one word changed: %d of %d accepted\n", accepted, tries);
}

static void lenient(void)
{
	int line = 0, i, m, n, len;
	icode_settings s, d;
	char code[8192], copy[8192], text[16384], msg[1024], *words[ICODE_MAX_WORDS];
	memset(&s, 0, sizeof s);
	s.timezone = "Europe/Oslo";
	s.keyboard = "no";
	s.locale = "nb-NO";
	strcpy(s.username, "kari");
	s.os = "tinyhat";
	s.osflags = 5;
	if (icode_encode(&s, code, sizeof code, msg, sizeof msg) != ICODE_OK)
		FAIL("%s", msg);
	canonical(&s);
	for (i = 0; i < 6; i++) {
		n = split(strcpy(copy, code), words);
		len = 0;
		for (m = 0; m < n; m++) {
			const icode_slot *slot = &icode_slots[m % ICODE_UNIT];
			char w[64];
			size_t wl;
			snprintf(w, sizeof w, "%s", words[m]);
			wl = strlen(w);
			if (i == 1)
				for (wl = 0; w[wl]; wl++)
					w[wl] = (char)(w[wl] >= 'a' && w[wl] <= 'z' ? w[wl] - 32 : w[wl]);
			if (i == 3 && wl > 5 && w[wl - 1] == 's')
				w[wl - 1] = 0;
			if (i == 4 && wl > 4) {
				int full = icode_match(slot, &(icode_token){ words[m], (int)wl, 0 });
				if (icode_match(slot, &(icode_token){ words[m], 4, 0 }) == full)
					w[4] = 0;
			}
			len += snprintf(text + len, sizeof text - (size_t)len, "%s%s", m ? (i == 5 ? "\n\n" : " ") : "", w);
		}
		if (i == 0)
			snprintf(text, sizeof text, "%s", code);
		if (icode_decode(text, &d, msg, sizeof msg) != ICODE_OK || !same(&s, &d))
			FAIL("lenient %d: %s: %s", i, text, msg);
	}
}

static void hostile(void)
{
	int line = 0, i, rc;
	static char text[1 << 17];
	icode_settings s;
	char msg[1024];
	double t0;
	for (int n = 0; n < 3; n++) {
		int len = 0, words = n == 0 ? 293 : n == 1 ? 511 : ICODE_MAX_WORDS + 1;
		for (i = 0; i < words; i++) {
			const icode_slot *slot = &icode_slots[i % ICODE_UNIT];
			len += snprintf(text + len, sizeof text - (size_t)len, "%s%s", i ? " " : "", slot->words[rnd((unsigned)slot->n)]);
		}
		t0 = seconds();
		rc = icode_decode(text, &s, msg, sizeof msg);
		if (rc == ICODE_OK || seconds() - t0 > 1.0)
			FAIL("hostile %d words: %d %s in %.2f s", words, rc, msg, seconds() - t0);
		if (n == 2 && strcmp(msg, "The code is too long."))
			FAIL("hostile %d words: %s", words, msg);
	}
	memset(text, 'a', 100000);
	text[100000] = 0;
	t0 = seconds();
	icode_decode(text, &s, msg, sizeof msg);
	if (seconds() - t0 > 1.0)
		FAIL("one long word took %.2f s", seconds() - t0);
}

int main(int argc, char **argv)
{
	int n = vectors(argc > 1 ? argv[1] : "testdata/vectors.txt");
	if (n <= 0)
		return 1;
	printf("vectors: %d\n", n);
	round_trips();
	one_word_changed();
	lenient();
	hostile();
	if (failures) {
		fprintf(stderr, "%d failures\n", failures);
		return 1;
	}
	puts("ok");
	return 0;
}
