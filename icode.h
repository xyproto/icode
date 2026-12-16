#pragma once
#include <glib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const char words_txt[] = {
#embed "words.txt"
    , 0};
static const char zones_txt[] = {
#embed "zones.txt"
    , 0};
static const char keyboards_txt[] = {
#embed "keyboards.txt"
    , 0};
static const char locales_txt[] = {
#embed "locales.txt"
    , 0};
static const char extras_txt[] = {
#embed "extras.txt"
    , 0};

enum {
  R_VER = 2,
  R_TZ = 432,
  R_KB = 112,
  R_LOC = 80,
  R_LAYOUT = 3,
  R_FS = 2,
  R_SEC = 4,
  R_PKG = 1024
};
enum { SLOTS = 9, LAYOUTS = 2 };
enum { SEC_NONE, SEC_OPEN, SEC_WPA2, SEC_WPA3 };

#define SPACE (1ULL << 51)

typedef struct {
  char **code;
  char **name;
  int n;
} list;

static list zones, keyboards, locales, extras, groups[7];

static const char *numbers[] = {"two",      "three",   "four",    "five",
                                "six",      "seven",   "eight",   "nine",
                                "ten",      "eleven",  "twelve",  "thirteen",
                                "fourteen", "fifteen", "sixteen", "seventeen"};
static const int group_size[] = {64, 32, 32, 128, 128, 64, 128};
static const char *slot_what[SLOTS] = {
    "a number",      "a word for the hats",    "a color",
    "a kind of hat", "something the hats do",  "a place",
    "a number",      "a word for the animals", "animals"};
static list slots[SLOTS];

typedef struct {
  int tz, kb, loc, layout, fs, sec;
  unsigned pkgs;
  char ssid[33];
  char pass[64];
} settings;

static const char *layout_codes[] = {"whole-disk", "whole-disk-with-swap"};
static const char *fs_codes[] = {"xfs", "ext4"};
static const char *sec_codes[] = {"none", "open", "wpa2", "wpa3"};

static inline void load(list *l, const char *text) {
  char **lines = g_strsplit(text, "\n", -1);
  int n = 0;
  for (char **p = lines; *p; p++)
    n += **p != 0;
  l->code = g_new0(char *, n + 1);
  l->name = g_new0(char *, n + 1);
  l->n = 0;
  for (char **p = lines; *p; p++) {
    if (!**p)
      continue;
    char *tab = strchr(*p, '\t');
    l->code[l->n] = tab ? g_strndup(*p, tab - *p) : g_strdup(*p);
    l->name[l->n] = g_strdup(tab ? tab + 1 : *p);
    l->n++;
  }
  g_strfreev(lines);
}

static inline int find(const list *l, const char *code) {
  for (int i = 0; i < l->n; i++)
    if (!strcmp(l->code[i], code))
      return i;
  return -1;
}

static inline void load_lists(void) {
  load(&zones, zones_txt);
  load(&keyboards, keyboards_txt);
  load(&locales, locales_txt);
  load(&extras, extras_txt);
  char **parts = g_strsplit(words_txt, "\n\n", -1);
  for (int i = 0; i < 7; i++) {
    if (!parts[i])
      g_error("words.txt has too few word groups");
    load(&groups[i], parts[i]);
    if (groups[i].n != group_size[i])
      g_error("words.txt group %d has %d words, not %d", i + 1, groups[i].n,
              group_size[i]);
  }
  g_strfreev(parts);
  list nums = {(char **)numbers, (char **)numbers, 16};
  list order[SLOTS] = {nums,      groups[0], groups[1], groups[2], groups[3],
                       groups[4], nums,      groups[5], groups[6]};
  memcpy(slots, order, sizeof slots);
  if (zones.n > R_TZ || keyboards.n > R_KB || locales.n > R_LOC ||
      extras.n > 10)
    g_error("the built-in lists do not fit the installation code");
}

static inline uint64_t mix(uint64_t x) {
  x += 0x9e3779b97f4a7c15ULL;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
  return x ^ (x >> 31);
}

static inline uint64_t round_key(const int d[SLOTS], int skip, int round) {
  uint64_t h = (uint64_t)(round * SLOTS + skip) * 0x9e3779b97f4a7c15ULL;
  for (int j = 0; j < SLOTS; j++)
    if (j != skip)
      h = mix(h ^ ((uint64_t)d[j] << (7 * j % 57)));
  return h;
}

static inline void scramble(int d[SLOTS], int forward) {
  for (int k = 0; k < 4 * SLOTS; k++) {
    int step = forward ? k : 4 * SLOTS - 1 - k, i = step % SLOTS,
        n = slots[i].n;
    int key = (int)(round_key(d, i, step / SLOTS) % (uint64_t)n);
    d[i] = forward ? (d[i] + key) % n : (d[i] + n - key) % n;
  }
}

static inline uint64_t payload_space(void) {
  return (uint64_t)R_VER * R_TZ * R_KB * R_LOC * R_LAYOUT * R_FS * R_SEC *
         R_PKG;
}

static inline uint64_t pack(const settings *s) {
  uint64_t p = 0;
  p = p * R_TZ + (uint64_t)s->tz;
  p = p * R_KB + (uint64_t)s->kb;
  p = p * R_LOC + (uint64_t)s->loc;
  p = p * R_LAYOUT + (uint64_t)s->layout;
  p = p * R_FS + (uint64_t)s->fs;
  p = p * R_SEC + (uint64_t)s->sec;
  p = p * R_PKG + s->pkgs;
  return p;
}

static inline int unpack(uint64_t p, settings *s) {
  memset(s, 0, sizeof *s);
  s->pkgs = (unsigned)(p % R_PKG);
  p /= R_PKG;
  s->sec = (int)(p % R_SEC);
  p /= R_SEC;
  s->fs = (int)(p % R_FS);
  p /= R_FS;
  s->layout = (int)(p % R_LAYOUT);
  p /= R_LAYOUT;
  s->loc = (int)(p % R_LOC);
  p /= R_LOC;
  s->kb = (int)(p % R_KB);
  p /= R_KB;
  s->tz = (int)(p % R_TZ);
  p /= R_TZ;
  return p == 0 && s->tz < zones.n && s->kb < keyboards.n &&
         s->loc < locales.n && s->layout < LAYOUTS &&
         (s->pkgs >> extras.n) == 0;
}

static inline uint64_t wifi_hash(const char *ssid, const char *pass) {
  uint64_t h = 0xcbf29ce484222325ULL;
  for (const char *c = ssid; *c; c++)
    h = (h ^ (unsigned char)*c) * 0x100000001b3ULL;
  h = (h ^ 0xff) * 0x100000001b3ULL;
  for (const char *c = pass; *c; c++)
    h = (h ^ (unsigned char)*c) * 0x100000001b3ULL;
  return mix(h);
}

static inline uint64_t check_of(uint64_t p, const settings *s) {
  return mix(p ^ wifi_hash(s->sec == SEC_NONE ? "" : s->ssid,
                           s->sec >= SEC_WPA2 ? s->pass : "")) %
         (SPACE / payload_space());
}

static inline char *code_text(const settings *s) {
  uint64_t p = pack(s), v = p * (SPACE / payload_space()) + check_of(p, s);
  int d[SLOTS];
  for (int i = SLOTS - 1; i >= 0; i--) {
    d[i] = (int)(v % (uint64_t)slots[i].n);
    v /= (uint64_t)slots[i].n;
  }
  scramble(d, 1);
  GString *g = g_string_new(NULL);
  g_string_append_printf(
      g, "%s %s %s %s %s in the %s with %s %s %s", slots[0].code[d[0]],
      slots[1].code[d[1]], slots[2].code[d[2]], slots[3].code[d[3]],
      slots[4].code[d[4]], slots[5].code[d[5]], slots[6].code[d[6]],
      slots[7].code[d[7]], slots[8].code[d[8]]);
  if (s->sec == SEC_OPEN)
    g_string_append_printf(g, ", and wave at \"%s\"", s->ssid);
  else if (s->sec != SEC_NONE)
    g_string_append_printf(g, ", and whisper \"%s\" to \"%s\"", s->pass,
                           s->ssid);
  g_string_append_c(g, '.');
  g->str[0] = g_ascii_toupper(g->str[0]);
  return g_string_free(g, FALSE);
}

static inline int slot_index(const list *l, const char *t) {
  for (int i = 0; i < l->n; i++)
    if (!strcmp(l->code[i], t))
      return i;
  size_t n = strlen(t);
  for (int cut = 1; cut <= 2; cut++)
    if (n > (size_t)cut + 2 && t[n - 1] == 's')
      for (int i = 0; i < l->n; i++)
        if (strlen(l->code[i]) == n - cut && !strncmp(l->code[i], t, n - cut))
          return i;
  int hit = -1;
  for (int i = 0; i < l->n && n >= 3; i++)
    if (!strncmp(l->code[i], t, n))
      hit = hit == -1 ? i : -2;
  return hit >= 0 ? hit : -1;
}

enum { CODE_OK, CODE_PARTIAL, CODE_BAD };

static inline int parse_code(const char *input, settings *s, char **msg) {
  *msg = NULL;
  memset(s, 0, sizeof *s);
  GString *t = g_string_new(input);
  g_string_replace(t, "“", "\"", 0);
  g_string_replace(t, "”", "\"", 0);
  g_string_replace(t, "„", "\"", 0);
  char *text = g_string_free(t, FALSE), *q = strchr(text, '"');
  char *words_part = g_ascii_strdown(text, q ? q - text : -1);
  for (char *c = words_part; *c; c++)
    if (!g_ascii_isalpha(*c))
      *c = ' ';
  static const char *const filler[] = {"in",   "the",   "with",    "and",
                                       "a",    "an",    "at",      "to",
                                       "wave", "waves", "whisper", "whispers"};
  char **tokens = g_strsplit(words_part, " ", -1);
  int d[SLOTS], n = 0, rc = CODE_OK;
  for (char **tk = tokens; *tk && rc == CODE_OK; tk++) {
    int skip = !**tk;
    for (size_t f = 0; f < G_N_ELEMENTS(filler) && !skip; f++)
      skip = !strcmp(*tk, filler[f]);
    if (skip)
      continue;
    if (n == SLOTS) {
      *msg = g_strdup_printf(
          "“%s” is one word too many. The sentence has %d hat words.", *tk,
          SLOTS);
      rc = CODE_BAD;
    } else if ((d[n] = slot_index(&slots[n], *tk)) < 0) {
      *msg = g_strdup_printf(
          "“%s” does not fit here. Word %d is %s, like “%s”.", *tk, n + 1,
          slot_what[n], slots[n].code[n == 0 || n == 6 ? 3 : 0]);
      rc = CODE_BAD;
    } else
      n++;
  }
  g_strfreev(tokens);
  g_free(words_part);
  if (rc == CODE_OK && n < SLOTS) {
    *msg = g_strdup_printf("%d of %d hat words", n, SLOTS);
    rc = CODE_PARTIAL;
  }
  char ssid[64] = "", pass[128] = "";
  int quoted = 0;
  if (rc == CODE_OK && q) {
    char *last = strrchr(text, '"'), *to = g_strrstr(q, "\" to \"");
    if (last == q) {
      *msg = g_strdup("The Wi-Fi part needs its closing quote.");
      rc = CODE_PARTIAL;
    } else if (to && to > q && to + 6 <= last) {
      snprintf(pass, sizeof pass, "%.*s", (int)(to - q - 1), q + 1);
      snprintf(ssid, sizeof ssid, "%.*s", (int)(last - to - 6), to + 6);
      quoted = 2;
    } else {
      snprintf(ssid, sizeof ssid, "%.*s", (int)(last - q - 1), q + 1);
      quoted = 1;
    }
  }
  g_free(text);
  if (rc != CODE_OK)
    return rc;
  scramble(d, 0);
  uint64_t v = 0, k = SPACE / payload_space();
  for (int i = 0; i < SLOTS; i++)
    v = v * (uint64_t)slots[i].n + (uint64_t)d[i];
  uint64_t p = v / k;
  settings c;
  if (p >= payload_space() || !unpack(p, &c) ||
      (quoted == 0) != (c.sec == SEC_NONE) ||
      (quoted == 1) != (c.sec == SEC_OPEN) || strlen(ssid) > 32 ||
      strlen(pass) > 63) {
    *msg = g_strdup(quoted ? "The hat words, the Wi-Fi name or the password do "
                             "not match. Check the spelling and the order."
                           : "This is not an installation code. Check the "
                             "spelling and the order of the words.");
    return CODE_BAD;
  }
  snprintf(c.ssid, sizeof c.ssid, "%s", ssid);
  snprintf(c.pass, sizeof c.pass, "%s", pass);
  if (v % k != check_of(p, &c)) {
    *msg = g_strdup(quoted ? "The hat words, the Wi-Fi name or the password do "
                             "not match. Check the spelling and the order."
                           : "This is not an installation code. Check the "
                             "spelling and the order of the words.");
    return CODE_BAD;
  }
  *s = c;
  return CODE_OK;
}
