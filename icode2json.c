#include <stdlib.h>

#include "icode.h"

static void put_string(GString *g, const char *s) {
  g_string_append_c(g, '"');
  for (const unsigned char *c = (const unsigned char *)s; *c; c++) {
    if (*c == '"' || *c == '\\')
      g_string_append_printf(g, "\\%c", *c);
    else if (*c == '\n')
      g_string_append(g, "\\n");
    else if (*c == '\t')
      g_string_append(g, "\\t");
    else if (*c < 0x20)
      g_string_append_printf(g, "\\u%04x", *c);
    else
      g_string_append_c(g, (char)*c);
  }
  g_string_append_c(g, '"');
}

static void put_field(GString *g, const char *key, const char *value) {
  g_string_append(g, "  ");
  put_string(g, key);
  g_string_append(g, ": ");
  put_string(g, value);
  g_string_append(g, ",\n");
}

static char *to_json(const settings *s) {
  GString *g = g_string_new("{\n  \"icode\": 1,\n");
  put_field(g, "timezone", zones.code[s->tz]);
  put_field(g, "keyboard", keyboards.code[s->kb]);
  put_field(g, "locale", locales.code[s->loc]);
  put_field(g, "layout", layout_codes[s->layout]);
  put_field(g, "filesystem", fs_codes[s->fs]);
  g_string_append(g, "  \"packages\": [");
  int first = 1;
  for (int i = 0; i < extras.n; i++)
    if (s->pkgs & (1u << i)) {
      g_string_append(g, first ? "" : ", ");
      put_string(g, extras.code[i]);
      first = 0;
    }
  g_string_append(g, "],\n  \"wifi\": ");
  if (s->sec == SEC_NONE)
    g_string_append(g, "null");
  else {
    g_string_append(g, "{ \"security\": ");
    put_string(g, sec_codes[s->sec]);
    g_string_append(g, ", \"ssid\": ");
    put_string(g, s->ssid);
    if (s->sec >= SEC_WPA2) {
      g_string_append(g, ", \"password\": ");
      put_string(g, s->pass);
    }
    g_string_append(g, " }");
  }
  g_string_append(g, "\n}\n");
  return g_string_free(g, FALSE);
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
  if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
    printf("Usage: icode2json [SENTENCE...]\n\n"
           "Checks an ICODE, an installation code that is a sentence about "
           "hats, and prints its settings as JSON.\n"
           "The sentence is read from standard input when no arguments are "
           "given.\n");
    return 0;
  }
  load_lists();
  char *input = argc > 1 ? g_strjoinv(" ", argv + 1) : read_all(stdin);
  g_strstrip(input);
  settings s;
  char *msg = NULL;
  int rc = parse_code(input, &s, &msg);
  g_free(input);
  if (rc != CODE_OK) {
    fprintf(stderr, "icode2json: %s\n", msg ? msg : "This is not an ICODE.");
    g_free(msg);
    return rc == CODE_PARTIAL ? 2 : 1;
  }
  char *json = to_json(&s);
  fputs(json, stdout);
  g_free(json);
  return 0;
}
