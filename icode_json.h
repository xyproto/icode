#ifndef ICODE_JSON_H
#define ICODE_JSON_H

#include <stdio.h>
#include <string.h>

#include "icode.h"

#if defined(__GNUC__)
#define ICODE_JSON_API static __attribute__((unused))
#else
#define ICODE_JSON_API static
#endif

typedef struct {
	icode_settings s;
	char pool[2048];
	size_t used;
} icode_json;

typedef struct {
	const char *p, *end;
	char *msg;
	size_t msgsize;
} icode_jr;

static int icode_jfail(icode_jr *r, const char *fmt, const char *a, const char *b)
{
	if (r->msg && r->msgsize)
		snprintf(r->msg, r->msgsize, fmt, a ? a : "", b ? b : "");
	return -1;
}

static void icode_jws(icode_jr *r)
{
	while (r->p < r->end && (*r->p == ' ' || *r->p == '\t' || *r->p == '\n' || *r->p == '\r'))
		r->p++;
}

static int icode_jlit(icode_jr *r, char c)
{
	icode_jws(r);
	if (r->p < r->end && *r->p == c) {
		r->p++;
		return 1;
	}
	return 0;
}

static int icode_jhex(icode_jr *r, unsigned *out)
{
	int i;
	*out = 0;
	if (r->end - r->p < 4)
		return -1;
	for (i = 0; i < 4; i++) {
		char c = *r->p++;
		*out <<= 4;
		if (c >= '0' && c <= '9')
			*out |= (unsigned)(c - '0');
		else if (c >= 'a' && c <= 'f')
			*out |= (unsigned)(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F')
			*out |= (unsigned)(c - 'A' + 10);
		else
			return -1;
	}
	return 0;
}

static int icode_jstr(icode_jr *r, char *out, size_t size)
{
	size_t n = 0;
	icode_jws(r);
	if (r->p >= r->end || *r->p != '"')
		return icode_jfail(r, "The JSON has a value that is not a string where a string belongs.%s%s", NULL, NULL);
	r->p++;
	for (;;) {
		unsigned char c;
		unsigned cp;
		char enc[4];
		int len = 1, i;
		if (r->p >= r->end)
			return icode_jfail(r, "The JSON ends inside a string.%s%s", NULL, NULL);
		c = (unsigned char)*r->p++;
		if (c == '"')
			break;
		if (c < 0x20)
			return icode_jfail(r, "The JSON has a control character inside a string.%s%s", NULL, NULL);
		if (c != '\\') {
			enc[0] = (char)c;
		} else {
			if (r->p >= r->end)
				return icode_jfail(r, "The JSON ends inside a string.%s%s", NULL, NULL);
			c = (unsigned char)*r->p++;
			switch (c) {
			case '"':
			case '\\':
			case '/':
				enc[0] = (char)c;
				break;
			case 'b':
				enc[0] = '\b';
				break;
			case 'f':
				enc[0] = '\f';
				break;
			case 'n':
				enc[0] = '\n';
				break;
			case 'r':
				enc[0] = '\r';
				break;
			case 't':
				enc[0] = '\t';
				break;
			case 'u':
				if (icode_jhex(r, &cp))
					return icode_jfail(r, "The JSON has a bad \\u escape.%s%s", NULL, NULL);
				if (cp >= 0xd800 && cp < 0xdc00) {
					unsigned lo;
					if (r->end - r->p < 2 || r->p[0] != '\\' || r->p[1] != 'u')
						return icode_jfail(r, "The JSON has a bad \\u escape.%s%s", NULL, NULL);
					r->p += 2;
					if (icode_jhex(r, &lo) || lo < 0xdc00 || lo >= 0xe000)
						return icode_jfail(r, "The JSON has a bad \\u escape.%s%s", NULL, NULL);
					cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
				} else if (cp >= 0xdc00 && cp < 0xe000)
					return icode_jfail(r, "The JSON has a bad \\u escape.%s%s", NULL, NULL);
				if (cp == 0)
					return icode_jfail(r, "The JSON has a zero character inside a string.%s%s", NULL, NULL);
				if (cp < 0x80)
					enc[0] = (char)cp;
				else if (cp < 0x800) {
					enc[0] = (char)(0xc0 | cp >> 6);
					enc[1] = (char)(0x80 | (cp & 0x3f));
					len = 2;
				} else if (cp < 0x10000) {
					enc[0] = (char)(0xe0 | cp >> 12);
					enc[1] = (char)(0x80 | (cp >> 6 & 0x3f));
					enc[2] = (char)(0x80 | (cp & 0x3f));
					len = 3;
				} else {
					enc[0] = (char)(0xf0 | cp >> 18);
					enc[1] = (char)(0x80 | (cp >> 12 & 0x3f));
					enc[2] = (char)(0x80 | (cp >> 6 & 0x3f));
					enc[3] = (char)(0x80 | (cp & 0x3f));
					len = 4;
				}
				break;
			default:
				return icode_jfail(r, "The JSON has a bad escape inside a string.%s%s", NULL, NULL);
			}
		}
		if (n + (size_t)len >= size)
			return icode_jfail(r, "The JSON has a string that is too long.%s%s", NULL, NULL);
		for (i = 0; i < len; i++)
			out[n++] = enc[i];
	}
	out[n] = 0;
	if (!icode_utf8_valid((const unsigned char *)out, n))
		return icode_jfail(r, "The JSON has a string that is not valid UTF-8.%s%s", NULL, NULL);
	return 0;
}

static int icode_jword(icode_jr *r, const char *w)
{
	size_t n = strlen(w);
	icode_jws(r);
	if ((size_t)(r->end - r->p) >= n && !memcmp(r->p, w, n)) {
		const char *q = r->p + n;
		if (q == r->end || !((*q >= 'a' && *q <= 'z') || (*q >= '0' && *q <= '9') || *q == '.' || *q == '-' || *q == '+' || *q == 'E')) {
			r->p = q;
			return 1;
		}
	}
	return 0;
}

static int icode_jkeep(icode_jr *r, icode_json *j, const char **dst)
{
	char buf[256];
	size_t n;
	if (icode_jstr(r, buf, sizeof buf))
		return -1;
	n = strlen(buf);
	if (j->used + n + 1 > sizeof j->pool)
		return icode_jfail(r, "The JSON is too long.%s%s", NULL, NULL);
	memcpy(j->pool + j->used, buf, n + 1);
	*dst = j->pool + j->used;
	j->used += n + 1;
	return 0;
}

static int icode_jos(icode_jr *r, icode_json *j)
{
	char flags[ICODE_MAX_FLAGS][64], key[64];
	int nflags = 0, have_name = 0, have_flags = 0, i, k;
	const icode_entry *e;
	size_t n;
	if (!icode_jlit(r, '{'))
		return icode_jfail(r, "“os” must be an object with “name” and “flags”.%s%s", NULL, NULL);
	if (!icode_jlit(r, '}'))
		for (;;) {
			if (icode_jstr(r, key, sizeof key))
				return -1;
			if (!icode_jlit(r, ':'))
				return icode_jfail(r, "The JSON is missing a colon after “%s”.%s", key, NULL);
			if (!strcmp(key, "name")) {
				if (have_name++)
					return icode_jfail(r, "“%s” is listed twice.%s", key, NULL);
				if (icode_jkeep(r, j, &j->s.os))
					return -1;
			} else if (!strcmp(key, "flags")) {
				if (have_flags++)
					return icode_jfail(r, "“%s” is listed twice.%s", key, NULL);
				if (!icode_jlit(r, '['))
					return icode_jfail(r, "“flags” must be a list of strings.%s%s", NULL, NULL);
				if (!icode_jlit(r, ']'))
					for (;;) {
						if (nflags == ICODE_MAX_FLAGS)
							return icode_jfail(r, "There are too many flags.%s%s", NULL, NULL);
						if (icode_jstr(r, flags[nflags++], sizeof flags[0]))
							return -1;
						if (icode_jlit(r, ']'))
							break;
						if (!icode_jlit(r, ','))
							return icode_jfail(r, "The JSON is missing a comma in “flags”.%s%s", NULL, NULL);
					}
			} else
				return icode_jfail(r, "“%s” is not a known setting in “os”.%s", key, NULL);
			if (icode_jlit(r, '}'))
				break;
			if (!icode_jlit(r, ','))
				return icode_jfail(r, "The JSON is missing a comma in “os”.%s%s", NULL, NULL);
		}
	if (!have_name)
		return icode_jfail(r, "“os” needs a “name”.%s%s", NULL, NULL);
	if (icode_find("os", j->s.os) < 0)
		return icode_jfail(r, "“%s” is not a known operating system.%s", j->s.os, NULL);
	n = icode_os_flags(j->s.os, &e);
	for (i = 0; i < nflags; i++) {
		for (k = 0; k < (int)n && strcmp(e[k].code, flags[i]); k++)
			;
		if (k == (int)n)
			return icode_jfail(r, "“%s” is not a known setting for %s.", flags[i], j->s.os);
		if (j->s.osflags & 1UL << k)
			return icode_jfail(r, "“%s” is listed twice.%s", flags[i], NULL);
		j->s.osflags |= 1UL << k;
	}
	return 0;
}

ICODE_JSON_API int icode_json_read(const char *text, size_t len, icode_json *j, char *msg, size_t msgsize)
{
	static const char *const keys[] = { "icode", "timezone", "keyboard", "locale", "formats", "username", "development", "browser", "os" };
	icode_jr r;
	char key[64];
	unsigned seen = 0;
	size_t i;
	memset(j, 0, sizeof *j);
	r.p = text;
	r.end = text + len;
	r.msg = msg;
	r.msgsize = msgsize;
	if (msg && msgsize)
		msg[0] = 0;
	if (memchr(text, 0, len))
		return icode_jfail(&r, "The JSON has a zero byte.%s%s", NULL, NULL);
	if (!icode_jlit(&r, '{'))
		return icode_jfail(&r, "The JSON must be an object.%s%s", NULL, NULL);
	if (!icode_jlit(&r, '}'))
		for (;;) {
			if (icode_jstr(&r, key, sizeof key))
				return -1;
			if (!icode_jlit(&r, ':'))
				return icode_jfail(&r, "The JSON is missing a colon after “%s”.%s", key, NULL);
			for (i = 0; i < sizeof keys / sizeof keys[0] && strcmp(keys[i], key); i++)
				;
			if (i == sizeof keys / sizeof keys[0])
				return icode_jfail(&r, "“%s” is not a known setting.%s", key, NULL);
			if (seen & 1U << i)
				return icode_jfail(&r, "“%s” is listed twice.%s", key, NULL);
			seen |= 1U << i;
			switch (i) {
			case 0:
				if (!icode_jword(&r, "1"))
					return icode_jfail(&r, "Only icode version 1 is supported.%s%s", NULL, NULL);
				break;
			case 1:
				if (icode_jkeep(&r, j, &j->s.timezone))
					return -1;
				break;
			case 2:
				if (icode_jkeep(&r, j, &j->s.keyboard))
					return -1;
				break;
			case 3:
				if (icode_jkeep(&r, j, &j->s.locale))
					return -1;
				break;
			case 4:
				if (icode_jkeep(&r, j, &j->s.formats))
					return -1;
				break;
			case 5: {
				char name[256];
				if (icode_jstr(&r, name, sizeof name))
					return -1;
				if (strlen(name) > ICODE_USERNAME_MAX)
					return icode_jfail(&r, "The user name is too long.%s%s", NULL, NULL);
				strcpy(j->s.username, name);
				break;
			}
			case 6:
				if (icode_jword(&r, "true"))
					j->s.development = 1;
				else if (!icode_jword(&r, "false"))
					return icode_jfail(&r, "“development” must be true or false.%s%s", NULL, NULL);
				break;
			case 7:
				if (icode_jkeep(&r, j, &j->s.browser))
					return -1;
				break;
			default:
				if (icode_jos(&r, j))
					return -1;
			}
			if (icode_jlit(&r, '}'))
				break;
			if (!icode_jlit(&r, ','))
				return icode_jfail(&r, "The JSON is missing a comma after “%s”.%s", key, NULL);
		}
	icode_jws(&r);
	if (r.p != r.end)
		return icode_jfail(&r, "The JSON has more after the settings.%s%s", NULL, NULL);
	return 0;
}

ICODE_JSON_API void icode_json_quote(FILE *f, const char *s)
{
	fputc('"', f);
	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;
		if (c == '"' || c == '\\')
			fprintf(f, "\\%c", c);
		else if (c < 0x20 || c == 0x7f)
			fprintf(f, "\\u%04x", c);
		else
			fputc(c, f);
	}
	fputc('"', f);
}

ICODE_JSON_API void icode_json_write(FILE *f, const icode_settings *s, int pretty)
{
	const char *keys[] = { "timezone", "keyboard", "locale", "formats", "username", "browser" };
	const char *vals[6];
	const char *nl = pretty ? "\n  " : "", *sep = pretty ? ": " : ":";
	const icode_entry *e;
	size_t i, n;
	int first = 1;
	vals[0] = s->timezone;
	vals[1] = s->keyboard;
	vals[2] = s->locale;
	vals[3] = s->formats;
	vals[4] = *s->username ? s->username : NULL;
	vals[5] = s->browser;
	fprintf(f, "{%s\"icode\"%s%d", nl, sep, ICODE_VERSION);
	for (i = 0; i < 6; i++) {
		if (i == 5 && s->development)
			fprintf(f, ",%s\"development\"%strue", nl, sep);
		if (!vals[i] || !*vals[i])
			continue;
		fprintf(f, ",%s\"%s\"%s", nl, keys[i], sep);
		icode_json_quote(f, vals[i]);
	}
	if (s->os && *s->os) {
		fprintf(f, ",%s\"os\"%s{%s\"name\"%s", nl, sep, pretty ? "\n    " : "", sep);
		icode_json_quote(f, s->os);
		n = icode_os_flags(s->os, &e);
		if (s->osflags) {
			fprintf(f, ",%s\"flags\"%s[", pretty ? "\n    " : "", sep);
			first = 1;
			for (i = 0; i < n && i < ICODE_MAX_FLAGS; i++)
				if (s->osflags & 1UL << i) {
					fprintf(f, "%s%s", first ? "" : ",", pretty ? "\n      " : "");
					icode_json_quote(f, e[i].code);
					first = 0;
				}
			fprintf(f, "%s]", pretty ? "\n    " : "");
		}
		fprintf(f, "%s}", pretty ? "\n  " : "");
	}
	fprintf(f, "%s}\n", pretty ? "\n" : "");
}

#endif
