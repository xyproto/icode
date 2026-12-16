#include <stdlib.h>

#include "icode.h"

enum { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };

typedef struct json {
  int type;
  char *str;
  char *key;
  struct json *kids;
  struct json *next;
} json;

typedef struct {
  const char *p;
  const char *err;
} parser;

static void ws(parser *ps) {
  while (*ps->p == ' ' || *ps->p == '\t' || *ps->p == '\n' || *ps->p == '\r')
    ps->p++;
}

static int hex4(const char *p) {
  int v = 0;
  for (int i = 0; i < 4; i++) {
    int c = g_ascii_xdigit_value(p[i]);
    if (c < 0)
      return -1;
    v = v * 16 + c;
  }
  return v;
}

static char *parse_string(parser *ps) {
  if (*ps->p != '"') {
    ps->err = "a string was expected";
    return NULL;
  }
  ps->p++;
  GString *g = g_string_new(NULL);
  while (*ps->p && *ps->p != '"') {
    unsigned char c = (unsigned char)*ps->p++;
    if (c < 0x20) {
      ps->err = "strings cannot hold control characters";
      break;
    }
    if (c != '\\') {
      g_string_append_c(g, (char)c);
      continue;
    }
    char e = *ps->p++;
    const char *plain = strchr("\"\\/bfnrt", e);
    if (e && plain) {
      g_string_append_c(g, "\"\\/\b\f\n\r\t"[plain - "\"\\/bfnrt"]);
      continue;
    }
    int u = e == 'u' ? hex4(ps->p) : -1;
    if (u < 0) {
      ps->err = "a string has a bad escape";
      break;
    }
    ps->p += 4;
    if (u >= 0xd800 && u < 0xdc00 && ps->p[0] == '\\' && ps->p[1] == 'u') {
      int lo = hex4(ps->p + 2);
      if (lo >= 0xdc00 && lo < 0xe000) {
        u = 0x10000 + ((u - 0xd800) << 10) + (lo - 0xdc00);
        ps->p += 6;
      }
    }
    if (u >= 0xd800 && u < 0xe000) {
      ps->err = "a string has a lone surrogate";
      break;
    }
    g_string_append_unichar(g, (gunichar)u);
  }
  if (!ps->err && *ps->p != '"')
    ps->err = "a string is not closed";
  if (ps->err) {
    g_string_free(g, TRUE);
    return NULL;
  }
  ps->p++;
  return g_string_free(g, FALSE);
}

static json *parse_value(parser *ps, int depth);

static json *parse_list(parser *ps, int depth, char close, int keyed) {
  json *v = g_new0(json, 1), **tail = &v->kids;
  v->type = keyed ? J_OBJ : J_ARR;
  ps->p++;
  ws(ps);
  if (*ps->p == close) {
    ps->p++;
    return v;
  }
  for (;;) {
    char *key = NULL;
    if (keyed) {
      ws(ps);
      if (!(key = parse_string(ps)))
        return v;
      ws(ps);
      if (*ps->p++ != ':') {
        g_free(key);
        ps->err = "a colon was expected after a key";
        return v;
      }
    }
    json *kid = parse_value(ps, depth + 1);
    if (!kid) {
      g_free(key);
      return v;
    }
    kid->key = key;
    *tail = kid;
    tail = &kid->next;
    ws(ps);
    if (*ps->p == ',') {
      ps->p++;
      continue;
    }
    if (*ps->p == close) {
      ps->p++;
      return v;
    }
    ps->err = keyed ? "a comma or } was expected" : "a comma or ] was expected";
    return v;
  }
}

static json *parse_value(parser *ps, int depth) {
  ws(ps);
  if (depth > 32) {
    ps->err = "the JSON is nested too deeply";
    return NULL;
  }
  json *v = NULL;
  if (*ps->p == '{' || *ps->p == '[')
    v = parse_list(ps, depth, *ps->p == '{' ? '}' : ']', *ps->p == '{');
  else if (*ps->p == '"') {
    char *s = parse_string(ps);
    if (s) {
      v = g_new0(json, 1);
      v->type = J_STR;
      v->str = s;
    }
  } else if (!strncmp(ps->p, "null", 4) || !strncmp(ps->p, "true", 4) ||
             !strncmp(ps->p, "false", 5)) {
    v = g_new0(json, 1);
    v->type = *ps->p == 'n' ? J_NULL : J_BOOL;
    v->str = g_strdup(*ps->p == 't' ? "true" : "false");
    ps->p += *ps->p == 'f' ? 5 : 4;
  } else if (*ps->p == '-' || g_ascii_isdigit(*ps->p)) {
    const char *start = ps->p;
    while (*ps->p && strchr("+-.eE0123456789", *ps->p))
      ps->p++;
    v = g_new0(json, 1);
    v->type = J_NUM;
    v->str = g_strndup(start, (gsize)(ps->p - start));
  } else
    ps->err = "a value was expected";
  return ps->err ? NULL : v;
}

static json *member(const json *o, const char *key) {
  json *found = NULL;
  for (json *k = o ? o->kids : NULL; k; k = k->next)
    if (!strcmp(k->key, key))
      found = k;
  return found;
}

static void fail(const char *fmt, const char *arg) {
  fprintf(stderr, "json2icode: ");
  fprintf(stderr, fmt, arg);
  fputc('\n', stderr);
  exit(1);
}

static const char *text_of(const json *o, const char *key,
                           const char *fallback) {
  json *v = member(o, key);
  if (!v || v->type == J_NULL) {
    if (!fallback)
      fail("“%s” is missing", key);
    return fallback;
  }
  if (v->type != J_STR)
    fail("“%s” must be a string", key);
  return v->str;
}

static int pick(const char *key, const char *value, const char *const *codes,
                int n) {
  for (int i = 0; i < n; i++)
    if (!strcmp(codes[i], value))
      return i;
  GString *g = g_string_new(NULL);
  for (int i = 0; i < n; i++)
    g_string_append_printf(g, "%s%s", i ? ", " : "", codes[i]);
  char *m = g_strdup_printf("“%s” must be one of: %s", key, g->str);
  g_string_free(g, TRUE);
  fail("%s", m);
  return -1;
}

static int pick_list(const char *key, const char *value, const list *l) {
  int i = find(l, value);
  if (i < 0) {
    char *m = g_strdup_printf("“%s” is not a known %s", value, key);
    fail("%s", m);
  }
  return i;
}

static char *read_all(FILE *f) {
  GString *g = g_string_new(NULL);
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, f)) > 0)
    g_string_append_len(g, buf, (gssize)n);
  return g_string_free(g, FALSE);
}

int main(int argc, char **argv) {
  if (argc > 2 ||
      (argc == 2 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")))) {
    printf("Usage: json2icode [FILE]\n\n"
           "Makes an ICODE, an installation code that is a sentence about "
           "hats, from JSON settings as printed by icode2json.\n"
           "The JSON is read from standard input when no file is given, or "
           "when FILE is -.\n");
    return argc > 2;
  }
  FILE *f = argc == 2 && strcmp(argv[1], "-") ? fopen(argv[1], "r") : stdin;
  if (!f)
    fail("cannot read %s", argv[1]);
  char *text = read_all(f);
  if (f != stdin)
    fclose(f);
  load_lists();
  parser ps = {text, NULL};
  json *root = parse_value(&ps, 0);
  ws(&ps);
  if (!ps.err && *ps.p)
    ps.err = "there is text after the JSON";
  if (ps.err) {
    char *m = g_strdup_printf("%s, at byte %ld", ps.err, (long)(ps.p - text));
    fail("%s", m);
  }
  if (root->type != J_OBJ)
    fail("%s", "the JSON must be an object");
  json *ver = member(root, "icode");
  if (ver && (ver->type != J_NUM || strcmp(ver->str, "1")))
    fail("%s", "only “icode”: 1 is supported");
  settings s;
  memset(&s, 0, sizeof s);
  s.tz = pick_list("timezone", text_of(root, "timezone", NULL), &zones);
  s.kb = pick_list("keyboard", text_of(root, "keyboard", NULL), &keyboards);
  s.loc = pick_list("locale", text_of(root, "locale", NULL), &locales);
  s.layout = pick("layout", text_of(root, "layout", layout_codes[0]),
                  layout_codes, LAYOUTS);
  s.fs =
      pick("filesystem", text_of(root, "filesystem", fs_codes[0]), fs_codes, 2);
  json *pk = member(root, "packages");
  if (pk && pk->type != J_NULL && pk->type != J_ARR)
    fail("%s", "“packages” must be a list of strings");
  for (json *k = pk && pk->type == J_ARR ? pk->kids : NULL; k; k = k->next) {
    if (k->type != J_STR)
      fail("%s", "“packages” must be a list of strings");
    s.pkgs |= 1u << pick_list("extra package", k->str, &extras);
  }
  json *w = member(root, "wifi");
  if (w && w->type != J_NULL && w->type != J_OBJ)
    fail("%s", "“wifi” must be an object or null");
  s.sec = w && w->type == J_OBJ
              ? pick("security", text_of(w, "security", NULL), sec_codes, 4)
              : SEC_NONE;
  if (s.sec != SEC_NONE) {
    const char *ssid = text_of(w, "ssid", NULL);
    if (!*ssid || strlen(ssid) > 32)
      fail("%s", "the Wi-Fi name must be 1 to 32 bytes");
    if (strchr(ssid, '"'))
      fail("%s", "the Wi-Fi name cannot contain \"");
    snprintf(s.ssid, sizeof s.ssid, "%s", ssid);
  }
  if (s.sec >= SEC_WPA2) {
    const char *pass = text_of(w, "password", NULL);
    if (strlen(pass) < 8 || strlen(pass) > 63)
      fail("%s", "the Wi-Fi password must be 8 to 63 characters");
    if (strchr(pass, '"'))
      fail("%s", "the Wi-Fi password cannot contain \"");
    snprintf(s.pass, sizeof s.pass, "%s", pass);
  }
  char *code = code_text(&s);
  puts(code);
  g_free(code);
  return 0;
}
