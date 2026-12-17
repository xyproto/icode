#ifndef ICODE_H
#define ICODE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ICODE_VERSION 1
#define ICODE_MAX_WORDS 512
#define ICODE_USERNAME_MAX 32
#define ICODE_MAX_FLAGS 32

enum { ICODE_OK = 0, ICODE_WRONG = 1, ICODE_INCOMPLETE = 2 };

typedef struct {
	const char *code;
	const char *name;
} icode_entry;

typedef struct {
	const char *timezone;
	const char *keyboard;
	const char *locale;
	const char *formats;
	char username[ICODE_USERNAME_MAX + 1];
	int development;
	const char *browser;
	const char *os;
	unsigned long osflags;
} icode_settings;

size_t icode_registry(const char *name, const icode_entry **entries);
size_t icode_os_flags(const char *os, const icode_entry **entries);
int icode_username_ok(const char *s);
int icode_encode(const icode_settings *s, char *out, size_t size, char *msg, size_t msgsize);
int icode_decode(const char *text, icode_settings *s, char *msg, size_t msgsize);

#ifdef __cplusplus
}
#endif

#endif

#if defined(ICODE_IMPLEMENTATION) && !defined(ICODE_IMPLEMENTED)
#define ICODE_IMPLEMENTED

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define ICODE_LEN(a) (sizeof(a) / sizeof((a)[0]))
#define ICODE_CHECK_BITS 12
#define ICODE_MAX_BITS 4096
#define ICODE_MAX_ID 1000000
#define ICODE_UNIT 9

typedef struct {
	const char *name;
	const icode_entry *entries;
	size_t n;
} icode_named_registry;

#include "icode_data.h"

static const char *const icode_numbers[16] = { "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven",
	"twelve", "thirteen", "fourteen", "fifteen", "sixteen", "seventeen" };

static const char *const icode_fillers[] = { "in", "the", "with", "and", "a", "an" };

static const char icode_lower[] = "abcdefghijklmnopqrstuvwxyz .-_!@";
static const char icode_digit[] = "0123456789#$%&*+";
static const char icode_upper[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ?/=,:'";

typedef struct {
	const char *const *words;
	int n;
	int bits;
	const char *what;
} icode_slot;

static const icode_slot icode_slots[ICODE_UNIT] = {
	{ icode_numbers, 16, 4, "a number" },
	{ icode_adjectives, 64, 6, "a word for the hats" },
	{ icode_colors, 32, 5, "a color" },
	{ icode_hats, 32, 5, "a kind of hat" },
	{ icode_verbs, 128, 7, "something the hats do" },
	{ icode_places, 128, 7, "a place" },
	{ icode_numbers, 16, 4, "a number" },
	{ icode_moods, 64, 6, "a word for the animals" },
	{ icode_animals, 128, 7, "animals" },
};

enum { ICODE_KIND_SETTINGS = 0 };
enum { ICODE_TYPE_UINT, ICODE_TYPE_STRING, ICODE_TYPE_LIST, ICODE_TYPE_BITS };
enum { ICODE_FIELD_FORMATS = 1, ICODE_FIELD_USERNAME, ICODE_FIELD_DEVELOPMENT, ICODE_FIELD_BROWSER, ICODE_FIELD_OS };

size_t icode_registry(const char *name, const icode_entry **entries)
{
	size_t i;
	for (i = 0; name && i < ICODE_LEN(icode_registries); i++)
		if (!strcmp(icode_registries[i].name, name)) {
			if (entries)
				*entries = icode_registries[i].entries;
			return icode_registries[i].n;
		}
	if (entries)
		*entries = NULL;
	return 0;
}

size_t icode_os_flags(const char *os, const icode_entry **entries)
{
	char name[64];
	if (!os || strlen(os) + 4 > sizeof name) {
		if (entries)
			*entries = NULL;
		return 0;
	}
	snprintf(name, sizeof name, "os-%s", os);
	return icode_registry(name, entries);
}

static int icode_find(const char *registry, const char *code)
{
	const icode_entry *r;
	size_t i, n = icode_registry(registry, &r);
	for (i = 0; code && i < n; i++)
		if (!strcmp(r[i].code, code))
			return (int)i;
	return -1;
}

int icode_username_ok(const char *s)
{
	size_t i, n = strlen(s);
	if (n < 1 || n > ICODE_USERNAME_MAX || !((s[0] >= 'a' && s[0] <= 'z') || s[0] == '_'))
		return 0;
	for (i = 1; i < n; i++)
		if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_' || s[i] == '-'))
			return 0;
	return 1;
}

typedef struct {
	unsigned char b[ICODE_MAX_BITS];
	int n;
	int pos;
} icode_bits;

typedef struct {
	char *buf;
	size_t size;
} icode_msg;

static void icode_say(icode_msg *m, const char *fmt, const char *a, const char *b)
{
	if (m->buf && m->size)
		snprintf(m->buf, m->size, fmt, a ? a : "", b ? b : "");
}

static int icode_put(icode_bits *w, uint64_t v, int n)
{
	int i;
	if (w->n + n > ICODE_MAX_BITS)
		return -1;
	for (i = n - 1; i >= 0; i--)
		w->b[w->n++] = (unsigned char)((v >> i) & 1);
	return 0;
}

static int icode_put_varint(icode_bits *w, uint64_t v)
{
	for (;;) {
		uint64_t g = v & 7;
		v >>= 3;
		if (v == 0)
			return icode_put(w, g, 4);
		if (icode_put(w, 8 | g, 4))
			return -1;
	}
}

static int icode_put_str(icode_bits *w, const char *s)
{
	size_t i, n = strlen(s);
	if (icode_put_varint(w, n))
		return -1;
	for (i = 0; i < n; i++) {
		const char *p;
		unsigned char c = (unsigned char)s[i];
		int err;
		if ((p = strchr(icode_lower, c)))
			err = icode_put(w, 0, 1) || icode_put(w, (uint64_t)(p - icode_lower), 5);
		else if ((p = strchr(icode_digit, c)))
			err = icode_put(w, 2, 2) || icode_put(w, (uint64_t)(p - icode_digit), 4);
		else if ((p = strchr(icode_upper, c)))
			err = icode_put(w, 6, 3) || icode_put(w, (uint64_t)(p - icode_upper), 5);
		else
			err = icode_put(w, 7, 3) || icode_put(w, c, 8);
		if (err)
			return -1;
	}
	return 0;
}

static const char *const icode_short = "The code ends too early.";

static int icode_get(icode_bits *r, int n, uint64_t *out, const char **err)
{
	int i;
	uint64_t v = 0;
	if (r->n - r->pos < n) {
		*err = icode_short;
		return -1;
	}
	for (i = 0; i < n; i++)
		v = v << 1 | r->b[r->pos++];
	*out = v;
	return 0;
}

static int icode_get_varint(icode_bits *r, uint64_t *out, const char **err)
{
	uint64_t v = 0, g;
	int shift;
	for (shift = 0;; shift += 3) {
		if (icode_get(r, 4, &g, err))
			return -1;
		if (shift > 60) {
			*err = "A number in the code is too large.";
			return -1;
		}
		v |= (g & 7) << shift;
		if (!(g & 8)) {
			if (g == 0 && shift > 0) {
				*err = "A number in the code is not written the shortest way.";
				return -1;
			}
			*out = v;
			return 0;
		}
	}
}

static int icode_utf8_valid(const unsigned char *s, size_t n)
{
	size_t i = 0, k;
	while (i < n) {
		unsigned char c = s[i];
		size_t len;
		uint32_t cp, min;
		if (c < 0x80) {
			i++;
			continue;
		} else if ((c & 0xe0) == 0xc0) {
			len = 2;
			cp = c & 0x1f;
			min = 0x80;
		} else if ((c & 0xf0) == 0xe0) {
			len = 3;
			cp = c & 0x0f;
			min = 0x800;
		} else if ((c & 0xf8) == 0xf0) {
			len = 4;
			cp = c & 0x07;
			min = 0x10000;
		} else
			return 0;
		if (i + len > n)
			return 0;
		for (k = 1; k < len; k++) {
			if ((s[i + k] & 0xc0) != 0x80)
				return 0;
			cp = cp << 6 | (s[i + k] & 0x3f);
		}
		if (cp < min || cp > 0x10ffff || (cp >= 0xd800 && cp < 0xe000))
			return 0;
		i += len;
	}
	return 1;
}

static int icode_get_str(icode_bits *r, char *buf, size_t max, const char **err)
{
	uint64_t n, i, v, bit;
	unsigned char tmp[ICODE_MAX_BITS / 6 + 1];
	if (icode_get_varint(r, &n, err))
		return -1;
	if (n > max) {
		*err = "A text in the code is too long.";
		return -1;
	}
	if (n >= sizeof tmp || n * 6 > (uint64_t)(r->n - r->pos)) {
		*err = icode_short;
		return -1;
	}
	for (i = 0; i < n; i++) {
		unsigned char c;
		if (icode_get(r, 1, &bit, err))
			return -1;
		if (bit == 0) {
			if (icode_get(r, 5, &v, err))
				return -1;
			c = (unsigned char)icode_lower[v];
		} else {
			if (icode_get(r, 1, &bit, err))
				return -1;
			if (bit == 0) {
				if (icode_get(r, 4, &v, err))
					return -1;
				c = (unsigned char)icode_digit[v];
			} else {
				if (icode_get(r, 1, &bit, err))
					return -1;
				if (bit == 0) {
					if (icode_get(r, 5, &v, err))
						return -1;
					c = (unsigned char)icode_upper[v];
				} else {
					if (icode_get(r, 8, &v, err))
						return -1;
					c = (unsigned char)v;
					if (c == 0) {
						*err = "A text in the code has a zero byte.";
						return -1;
					}
					if (strchr(icode_lower, c) || strchr(icode_digit, c) || strchr(icode_upper, c)) {
						*err = "A text in the code is not written the shortest way.";
						return -1;
					}
				}
			}
		}
		tmp[i] = c;
	}
	if (!icode_utf8_valid(tmp, (size_t)n)) {
		*err = "A text in the code is not valid UTF-8.";
		return -1;
	}
	if (buf) {
		memcpy(buf, tmp, (size_t)n);
		buf[n] = 0;
	}
	return 0;
}

static uint64_t icode_mix(uint64_t x)
{
	x += 0x9e3779b97f4a7c15ULL;
	x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
	x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
	return x ^ (x >> 31);
}

static uint64_t icode_checksum(const unsigned char *body, int n, int total)
{
	uint64_t h = 0xcbf29ce484222325ULL;
	int i, k;
	for (i = 0; i < n; i += 8) {
		unsigned char byte = 0;
		for (k = 0; k < 8; k++)
			byte = (unsigned char)(byte << 1 | (i + k < n ? body[i + k] : 0));
		h = (h ^ byte) * 0x100000001b3ULL;
	}
	return icode_mix(h ^ (uint64_t)total) >> (64 - ICODE_CHECK_BITS);
}

static void icode_whiten(unsigned char *body, int n, uint64_t check)
{
	uint64_t k = 0;
	int i;
	for (i = 0; i < n; i++) {
		if (i % 64 == 0)
			k = icode_mix(check << 32 | (uint64_t)(i / 64));
		body[i] ^= (unsigned char)((k >> (63 - i % 64)) & 1);
	}
}

static int icode_valid_count(int n)
{
	int r = n % ICODE_UNIT;
	return n > 0 && (r == 0 || r == 5 || r == 6);
}

static int icode_bits_for(int words)
{
	int i, n = 0;
	for (i = 0; i < words; i++)
		n += icode_slots[i % ICODE_UNIT].bits;
	return n;
}

static int icode_sentence(const icode_bits *payload, char *out, size_t size)
{
	static const char *const sep[ICODE_UNIT] = { ", and ", " ", " ", " ", " ", " in the ", " with ", " ", " " };
	icode_bits all;
	int words = 1, total, i, pos = 0;
	size_t used = 0;
	uint64_t check;
	while (!icode_valid_count(words) || icode_bits_for(words) < payload->n + ICODE_CHECK_BITS)
		words++;
	total = icode_bits_for(words);
	if (total > ICODE_MAX_BITS || words > ICODE_MAX_WORDS)
		return -1;
	memset(all.b, 0, (size_t)total);
	memcpy(all.b + ICODE_CHECK_BITS, payload->b, (size_t)payload->n);
	check = icode_checksum(all.b + ICODE_CHECK_BITS, total - ICODE_CHECK_BITS, total);
	icode_whiten(all.b + ICODE_CHECK_BITS, total - ICODE_CHECK_BITS, check);
	for (i = 0; i < ICODE_CHECK_BITS; i++)
		all.b[i] = (unsigned char)((check >> (ICODE_CHECK_BITS - 1 - i)) & 1);
	for (i = 0; i < words; i++) {
		const icode_slot *s = &icode_slots[i % ICODE_UNIT];
		int k, v = 0;
		const char *w, *gap = i ? sep[i % ICODE_UNIT] : "";
		size_t gl = strlen(gap), wl;
		for (k = 0; k < s->bits; k++)
			v = v << 1 | all.b[pos++];
		w = s->words[v];
		wl = strlen(w);
		if (used + gl + wl + 2 > size)
			return -1;
		memcpy(out + used, gap, gl);
		used += gl;
		memcpy(out + used, w, wl);
		if (i == 0)
			out[used] = (char)(out[used] - 'a' + 'A');
		used += wl;
	}
	out[used++] = '.';
	out[used] = 0;
	return 0;
}

static int icode_lookup(const char *registry, const char *what, const char *code, icode_msg *m)
{
	int i = icode_find(registry, code);
	if (i < 0)
		icode_say(m, "“%s” is not a known %s.", code, what);
	return i;
}

typedef struct {
	icode_bits *w;
	int prev;
} icode_fields;

static int icode_tag(icode_fields *f, int id, int type)
{
	int r = icode_put_varint(f->w, (uint64_t)((id - f->prev) << 2 | type));
	f->prev = id;
	return r;
}

static int icode_set(const char *s)
{
	return s && *s;
}

static int icode_encode_settings(const icode_settings *s, icode_bits *w, icode_msg *m)
{
	static const char *const regs[3] = { "timezones", "keyboards", "locales" };
	static const char *const whats[3] = { "timezone", "keyboard layout", "locale" };
	const char *codes[3];
	icode_fields f;
	int i, err = 0;
	codes[0] = s->timezone;
	codes[1] = s->keyboard;
	codes[2] = s->locale;
	f.w = w;
	f.prev = 0;
	err |= icode_put_varint(w, ICODE_KIND_SETTINGS);
	for (i = 0; i < 3; i++) {
		int k = 0;
		if (icode_set(codes[i]) && (k = icode_lookup(regs[i], whats[i], codes[i], m) + 1) == 0)
			return -1;
		err |= icode_put_varint(w, (uint64_t)k);
	}
	if (icode_set(s->formats) && !(icode_set(s->locale) && !strcmp(s->formats, s->locale))) {
		int k = icode_lookup("locales", "locale for formats", s->formats, m);
		if (k < 0)
			return -1;
		err |= icode_tag(&f, ICODE_FIELD_FORMATS, ICODE_TYPE_UINT) | icode_put_varint(w, (uint64_t)k);
	}
	if (memchr(s->username, 0, sizeof s->username) == NULL) {
		icode_say(m, "The user name is too long.", NULL, NULL);
		return -1;
	}
	if (*s->username) {
		if (!icode_username_ok(s->username)) {
			icode_say(m, "The user name must be 1 to 32 lowercase letters, digits, dashes and underscores, starting with a letter or underscore.", NULL, NULL);
			return -1;
		}
		err |= icode_tag(&f, ICODE_FIELD_USERNAME, ICODE_TYPE_STRING) | icode_put_str(w, s->username);
	}
	if (s->development)
		err |= icode_tag(&f, ICODE_FIELD_DEVELOPMENT, ICODE_TYPE_UINT) | icode_put_varint(w, 1);
	if (icode_set(s->browser)) {
		int k = icode_lookup("browsers", "web browser", s->browser, m);
		if (k < 0)
			return -1;
		err |= icode_tag(&f, ICODE_FIELD_BROWSER, ICODE_TYPE_UINT) | icode_put_varint(w, (uint64_t)k);
	}
	if (icode_set(s->os)) {
		int k = icode_lookup("os", "operating system", s->os, m);
		size_t nflags = icode_os_flags(s->os, NULL);
		if (k < 0)
			return -1;
		if (nflags < sizeof s->osflags * 8 && (s->osflags >> nflags) != 0) {
			icode_say(m, "Some of the settings for %s are not known.", s->os, NULL);
			return -1;
		}
		err |= icode_tag(&f, ICODE_FIELD_OS, ICODE_TYPE_LIST);
		if (s->osflags)
			err |= icode_put_varint(w, 2) | icode_put_varint(w, (uint64_t)k) | icode_put_varint(w, (uint64_t)s->osflags);
		else
			err |= icode_put_varint(w, 1) | icode_put_varint(w, (uint64_t)k);
	} else if (s->osflags) {
		icode_say(m, "Settings for an operating system need the name of the operating system.", NULL, NULL);
		return -1;
	}
	if (err)
		icode_say(m, "The code is too long.", NULL, NULL);
	return err ? -1 : 0;
}

int icode_encode(const icode_settings *s, char *out, size_t size, char *msg, size_t msgsize)
{
	icode_msg m;
	icode_bits w;
	m.buf = msg;
	m.size = msgsize;
	icode_say(&m, "%s%s", NULL, NULL);
	if (!out || size < 1) {
		icode_say(&m, "There is no room for the code.", NULL, NULL);
		return ICODE_WRONG;
	}
	out[0] = 0;
	w.n = 0;
	w.pos = 0;
	if (icode_encode_settings(s, &w, &m))
		return ICODE_WRONG;
	if (icode_sentence(&w, out, size)) {
		out[0] = 0;
		icode_say(&m, "There is no room for the code.", NULL, NULL);
		return ICODE_WRONG;
	}
	return ICODE_OK;
}

typedef struct {
	const char *p;
	int len;
	int end;
} icode_token;

typedef struct {
	int kind;
	icode_settings s;
	int have_formats;
	char warnings[1024];
} icode_part;

static void icode_warn(icode_part *d, const char *fmt, const char *what, unsigned long long v)
{
	size_t n = strlen(d->warnings);
	if (n + 2 < sizeof d->warnings) {
		if (n)
			d->warnings[n++] = '\n';
		snprintf(d->warnings + n, sizeof d->warnings - n, fmt, what, v);
	}
}

static void icode_warn_os(icode_part *d, const char *os)
{
	size_t n = strlen(d->warnings);
	if (n + 2 < sizeof d->warnings) {
		if (n)
			d->warnings[n++] = '\n';
		snprintf(d->warnings + n, sizeof d->warnings - n, "Some of the settings for %s are newer than this decoder and were left out.", os);
	}
}

static const char *icode_value(const char *registry, const char *what, uint64_t v, icode_part *d)
{
	const icode_entry *r;
	size_t n = icode_registry(registry, &r);
	if (v >= n) {
		icode_warn(d, "The %s is newer than this decoder (number %llu) and was left out.", what, (unsigned long long)v);
		return NULL;
	}
	return r[v].code;
}

static int icode_skip(icode_bits *r, int type, const char **err)
{
	uint64_t n, i, v;
	switch (type) {
	case ICODE_TYPE_UINT:
		return icode_get_varint(r, &v, err);
	case ICODE_TYPE_STRING:
		return icode_get_str(r, NULL, ICODE_MAX_BITS, err);
	case ICODE_TYPE_LIST:
		if (icode_get_varint(r, &n, err))
			return -1;
		if (n > (uint64_t)(r->n - r->pos) / 4) {
			*err = icode_short;
			return -1;
		}
		for (i = 0; i < n; i++)
			if (icode_get_varint(r, &v, err))
				return -1;
		return 0;
	default:
		if (icode_get_varint(r, &n, err))
			return -1;
		if ((uint64_t)(r->n - r->pos) < n) {
			*err = icode_short;
			return -1;
		}
		r->pos += (int)n;
		return 0;
	}
}

static int icode_want(int type, int want, const char **err)
{
	if (type != want) {
		*err = "A setting in the code has the wrong type.";
		return -1;
	}
	return 0;
}

static int icode_os_field(icode_bits *r, icode_part *d, const char **err)
{
	uint64_t n, i, v, os = 0, flags = 0;
	const icode_entry *e;
	size_t nflags;
	int extra = 0;
	if (icode_get_varint(r, &n, err))
		return -1;
	if (n > (uint64_t)(r->n - r->pos) / 4) {
		*err = icode_short;
		return -1;
	}
	for (i = 0; i < n; i++) {
		if (icode_get_varint(r, &v, err))
			return -1;
		if (i == 0)
			os = v;
		else if (i == 1)
			flags = v;
		else
			extra = 1;
	}
	if (n == 0) {
		*err = "A setting in the code has the wrong type.";
		return -1;
	}
	if (!(d->s.os = icode_value("os", "operating system", os, d)))
		return 0;
	nflags = icode_os_flags(d->s.os, &e);
	if (nflags > ICODE_MAX_FLAGS)
		nflags = ICODE_MAX_FLAGS;
	if (nflags < 64 && flags >> nflags) {
		flags &= ((uint64_t)1 << nflags) - 1;
		extra = 1;
	}
	d->s.osflags = (unsigned long)flags;
	if (extra)
		icode_warn_os(d, d->s.os);
	return 0;
}

static int icode_settings_field(icode_bits *r, icode_part *d, int id, int type, const char **err)
{
	icode_settings *s = &d->s;
	uint64_t v;
	switch (id) {
	case ICODE_FIELD_FORMATS:
	case ICODE_FIELD_DEVELOPMENT:
	case ICODE_FIELD_BROWSER:
		if (icode_want(type, ICODE_TYPE_UINT, err) || icode_get_varint(r, &v, err))
			return -1;
		if (id == ICODE_FIELD_FORMATS) {
			s->formats = icode_value("locales", "locale for formats", v, d);
			d->have_formats = 1;
		} else if (id == ICODE_FIELD_DEVELOPMENT)
			s->development = v != 0;
		else
			s->browser = icode_value("browsers", "web browser", v, d);
		return 1;
	case ICODE_FIELD_USERNAME:
		if (icode_want(type, ICODE_TYPE_STRING, err) || icode_get_str(r, s->username, ICODE_USERNAME_MAX, err))
			return -1;
		if (!icode_username_ok(s->username)) {
			*err = "The user name in the code is not valid.";
			return -1;
		}
		return 1;
	case ICODE_FIELD_OS:
		if (icode_want(type, ICODE_TYPE_LIST, err) || icode_os_field(r, d, err))
			return -1;
		return 1;
	}
	return 0;
}

static int icode_fields_read(icode_bits *r, icode_part *d, const char **err)
{
	uint64_t tag, bit, prev = 0;
	while (r->n - r->pos >= 4) {
		int known;
		uint64_t id;
		if (icode_get_varint(r, &tag, err))
			return -1;
		if (tag == 0)
			break;
		if (tag >> 2 == 0 || tag >> 2 > ICODE_MAX_ID - prev) {
			*err = "A field in the code is out of order.";
			return -1;
		}
		id = prev + (tag >> 2);
		prev = id;
		known = icode_settings_field(r, d, (int)id, (int)(tag & 3), err);
		if (known < 0)
			return -1;
		if (!known) {
			icode_warn(d, "Setting number %s%llu is newer than this decoder and was left out.", "", (unsigned long long)id);
			if (icode_skip(r, (int)(tag & 3), err))
				return -1;
		}
	}
	while (r->pos < r->n) {
		if (icode_get(r, 1, &bit, err))
			return -1;
		if (bit) {
			*err = "The code has extra data at the end.";
			return -1;
		}
	}
	return 0;
}

static int icode_payload(icode_bits *r, icode_part *d, const char **err)
{
	static const char *const regs[3] = { "timezones", "keyboards", "locales" };
	static const char *const whats[3] = { "timezone", "keyboard layout", "locale" };
	uint64_t kind, v;
	const char **dst[3];
	int i;
	memset(d, 0, sizeof *d);
	if (icode_get_varint(r, &kind, err))
		return -1;
	if (kind != ICODE_KIND_SETTINGS) {
		d->kind = -1;
		icode_warn(d, "One sentence is a kind of setting that is newer than this decoder (kind %s%llu) and was left out.", "",
			(unsigned long long)kind);
		return 0;
	}
	dst[0] = &d->s.timezone;
	dst[1] = &d->s.keyboard;
	dst[2] = &d->s.locale;
	for (i = 0; i < 3; i++) {
		if (icode_get_varint(r, &v, err))
			return -1;
		if (v > 0)
			*dst[i] = icode_value(regs[i], whats[i], v - 1, d);
	}
	if (icode_fields_read(r, d, err))
		return -1;
	if (!d->have_formats)
		d->s.formats = d->s.locale;
	return 0;
}

static int icode_eq(const icode_token *t, const char *w, int n)
{
	int i;
	for (i = 0; i < n; i++)
		if (!w[i] || (t->p[i] | 0x20) != w[i])
			return 0;
	return !w[n];
}

static int icode_match(const icode_slot *s, const icode_token *t)
{
	int i, cut, hit = -1;
	for (i = 0; i < s->n; i++)
		if (icode_eq(t, s->words[i], t->len))
			return i;
	for (cut = 1; cut <= 2; cut++)
		if (t->len > cut + 2 && (t->p[t->len - 1] | 0x20) == 's')
			for (i = 0; i < s->n; i++)
				if (icode_eq(t, s->words[i], t->len - cut))
					return i;
	if (t->len >= 3)
		for (i = 0; i < s->n; i++) {
			int k;
			for (k = 0; k < t->len && s->words[i][k] && (t->p[k] | 0x20) == s->words[i][k]; k++)
				;
			if (k == t->len) {
				if (hit != -1)
					return -1;
				hit = i;
			}
		}
	return hit;
}

static int icode_match_all(const icode_token *t, int n, int *idx)
{
	int i;
	for (i = 0; i < n; i++)
		if ((idx[i] = icode_match(&icode_slots[i % ICODE_UNIT], &t[i])) < 0)
			return i;
	return -1;
}

static int icode_unsentence(const int *idx, int words, icode_part *d, const char **err)
{
	icode_bits all;
	int i, k;
	uint64_t check = 0;
	all.n = 0;
	all.pos = 0;
	for (i = 0; i < words; i++)
		if (icode_put(&all, (uint64_t)idx[i], icode_slots[i % ICODE_UNIT].bits))
			return -2;
	for (k = 0; k < ICODE_CHECK_BITS; k++)
		check = check << 1 | all.b[k];
	icode_whiten(all.b + ICODE_CHECK_BITS, all.n - ICODE_CHECK_BITS, check);
	if (icode_checksum(all.b + ICODE_CHECK_BITS, all.n - ICODE_CHECK_BITS, all.n) != check)
		return -2;
	all.pos = ICODE_CHECK_BITS;
	return icode_payload(&all, d, err);
}

typedef struct {
	const icode_token *t;
	int *idx;
	int *lens;
	int nlens;
	int best;
	const char *payload_error;
	unsigned char failed[ICODE_MAX_WORDS + 1];
	icode_part d;
} icode_search;

static int icode_segment(icode_search *q, int at, int n)
{
	int bad, k;
	if (n == 0)
		return 1;
	if (q->failed[n])
		return 0;
	bad = icode_match_all(q->t + at, n, q->idx + at);
	if (bad < 0)
		bad = n;
	for (k = 1; k <= bad; k++) {
		const char *err = NULL;
		int rc;
		if (!icode_valid_count(k))
			continue;
		rc = icode_unsentence(q->idx + at, k, &q->d, &err);
		if (rc == -1 && at == 0 && k == n)
			q->payload_error = err;
		if (rc)
			continue;
		q->lens[q->nlens++] = k;
		if (icode_segment(q, at + k, n - k))
			return 1;
		q->nlens--;
	}
	q->failed[n] = 1;
	if (q->best > n)
		q->best = n;
	return 0;
}

static int icode_explain(const icode_token *t, int n, int *idx, icode_msg *m)
{
	int bad = icode_match_all(t, n, idx), i;
	if (bad >= 0) {
		const icode_slot *s = &icode_slots[bad % ICODE_UNIT];
		const char *example = bad % ICODE_UNIT == 0 || bad % ICODE_UNIT == 6 ? s->words[3] : s->words[0];
		char word[80];
		snprintf(word, sizeof word, "%.*s", t[bad].len > 64 ? 64 : t[bad].len, t[bad].p);
		for (i = 0; word[i]; i++)
			word[i] = (char)(word[i] | 0x20);
		if (m->buf && m->size)
			snprintf(m->buf, m->size, "“%s” does not fit here. Word %d is %s, like “%s”.", word, bad + 1, s->what, example);
		return ICODE_WRONG;
	}
	if (icode_valid_count(n)) {
		icode_say(m, "The words do not match. Check the spelling and the order, or keep typing.", NULL, NULL);
		return ICODE_INCOMPLETE;
	}
	if (m->buf && m->size)
		snprintf(m->buf, m->size, "%d words so far.", n);
	return ICODE_INCOMPLETE;
}

static int icode_is_filler(const char *p, int len)
{
	size_t i;
	icode_token t;
	t.p = p;
	t.len = len;
	for (i = 0; i < ICODE_LEN(icode_fillers); i++)
		if (icode_eq(&t, icode_fillers[i], len))
			return 1;
	return 0;
}

static void icode_append(icode_msg *m, const char *text)
{
	size_t n;
	if (!m->buf || !m->size || !*text)
		return;
	n = strlen(m->buf);
	snprintf(m->buf + n, m->size - n, "%s%s", n ? "\n" : "", text);
}

static int icode_letter(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

int icode_decode(const char *text, icode_settings *s, char *msg, size_t msgsize)
{
	icode_token tokens[ICODE_MAX_WORDS];
	int idx[ICODE_MAX_WORDS], lens[ICODE_MAX_WORDS];
	icode_search q;
	icode_msg m;
	int n = 0, start = 0, have_settings = 0;
	const char *p = text;
	m.buf = msg;
	m.size = msgsize;
	icode_say(&m, "%s%s", NULL, NULL);
	memset(s, 0, sizeof *s);
	while (*p) {
		if (icode_letter(*p)) {
			const char *w = p;
			while (icode_letter(*p))
				p++;
			if (!icode_is_filler(w, (int)(p - w))) {
				if (n == ICODE_MAX_WORDS) {
					icode_say(&m, "The code is too long.", NULL, NULL);
					return ICODE_WRONG;
				}
				tokens[n].p = w;
				tokens[n].len = p - w > 1024 ? 1024 : (int)(p - w);
				tokens[n].end = 0;
				n++;
			}
			continue;
		}
		if ((*p == '.' || *p == '!' || *p == '?') && n > 0)
			tokens[n - 1].end = 1;
		p++;
	}
	if (n == 0) {
		icode_say(&m, "Type the sentence about hats.", NULL, NULL);
		return ICODE_INCOMPLETE;
	}
	tokens[n - 1].end = 1;
	while (start < n) {
		int end = start, i, at;
		while (!tokens[end].end)
			end++;
		end++;
		memset(&q, 0, sizeof q);
		q.t = tokens + start;
		q.idx = idx + start;
		q.lens = lens;
		q.best = end - start;
		if (!icode_segment(&q, 0, end - start)) {
			memset(s, 0, sizeof *s);
			if (msg && msgsize)
				msg[0] = 0;
			if (q.payload_error) {
				icode_say(&m, "%s%s", q.payload_error, NULL);
				return ICODE_WRONG;
			}
			return icode_explain(tokens + end - q.best, q.best, idx + end - q.best, &m);
		}
		at = start;
		for (i = 0; i < q.nlens; i++) {
			const char *err = NULL;
			icode_match_all(tokens + at, lens[i], idx + at);
			icode_unsentence(idx + at, lens[i], &q.d, &err);
			at += lens[i];
			icode_append(&m, q.d.warnings);
			if (q.d.kind == ICODE_KIND_SETTINGS) {
				if (have_settings) {
					memset(s, 0, sizeof *s);
					icode_say(&m, "There are two sentences with settings. Use only one of them.", NULL, NULL);
					return ICODE_WRONG;
				}
				have_settings = 1;
				*s = q.d.s;
			}
		}
		start = end;
	}
	return ICODE_OK;
}

#endif
