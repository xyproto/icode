#define ICODE_IMPLEMENTATION
#include "icode_json.h"

#include <stdlib.h>

static const char usage[] = "Usage: icode2json [SENTENCE...]\n"
			    "       icode2json --list NAME\n"
			    "       icode2json --schema\n"
			    "\n"
			    "Decodes an ICODE, an installation code made of sentences about hats, and\n"
			    "prints the settings as JSON. The sentences are read from standard input\n"
			    "when no arguments are given.\n"
			    "\n"
			    "  --list NAME   print a registry: %s\n"
			    "  --schema      print the JSON Schema for the settings\n"
			    "  --version     print the ICODE version\n"
			    "\n"
			    "Exit status: 0 for a valid code, 1 for words that do not fit, 2 for a code\n"
			    "that is not complete or does not match yet.\n";

static void names(char *out, size_t size)
{
	size_t i, n = 0;
	out[0] = 0;
	for (i = 0; i < ICODE_LEN(icode_registries); i++)
		n += (size_t)snprintf(out + n, n < size ? size - n : 0, "%s%s", i ? ", " : "", icode_registries[i].name);
}

static void choices(const char *registry, const char *description, const char *indent)
{
	const icode_entry *e;
	size_t i, n = icode_registry(registry, &e);
	printf("{\n%s  \"description\": \"%s\",\n%s  \"type\": \"string\",\n%s  \"enum\": [", indent, description, indent, indent);
	for (i = 0; i < n; i++) {
		printf("%s\n%s    ", i ? "," : "", indent);
		icode_json_quote(stdout, e[i].code);
	}
	printf("\n%s  ]\n%s}", indent, indent);
}

static void schema(void)
{
	size_t i;
	printf("{\n"
	       "  \"$schema\": \"https://json-schema.org/draft/2020-12/schema\",\n"
	       "  \"$id\": \"https://raw.githubusercontent.com/xyproto/icode/main/icode.schema.json\",\n"
	       "  \"title\": \"ICODE settings\",\n"
	       "  \"description\": \"Installation settings, as decoded from an ICODE. Every setting is optional, and a setting that is "
	       "left out means: ask the user, or use the default of the installer.\",\n"
	       "  \"type\": \"object\",\n"
	       "  \"additionalProperties\": false,\n"
	       "  \"properties\": {\n"
	       "    \"icode\": {\n      \"description\": \"The ICODE format version.\",\n      \"const\": %d\n    },\n",
		ICODE_VERSION);
	printf("    \"timezone\": ");
	choices("timezones", "IANA timezone.", "    ");
	printf(",\n    \"keyboard\": ");
	choices("keyboards", "XKB keyboard layout, or layout(variant).", "    ");
	printf(",\n    \"locale\": ");
	choices("locales", "Language, as a BCP 47 language tag.", "    ");
	printf(",\n    \"formats\": ");
	choices("locales", "Formats for dates, times, numbers and money, as a BCP 47 language tag. The same as locale when left out.", "    ");
	printf(",\n    \"username\": {\n      \"description\": \"The preferred name of the first user account.\",\n"
	       "      \"type\": \"string\",\n      \"pattern\": \"^[a-z_][a-z0-9_-]{0,31}$\"\n    },\n"
	       "    \"development\": {\n      \"description\": \"Install development tools.\",\n      \"type\": \"boolean\"\n    },\n"
	       "    \"browser\": ");
	choices("browsers", "The preferred web browser.", "    ");
	printf(",\n    \"os\": {\n      \"description\": \"Settings for one operating system. Other systems ignore them.\",\n"
	       "      \"type\": \"object\",\n      \"additionalProperties\": false,\n      \"required\": [\"name\"],\n"
	       "      \"properties\": {\n        \"name\": ");
	choices("os", "The operating system.", "        ");
	printf(",\n        \"flags\": {\n          \"description\": \"Settings that are on. The ones that are left out are off.\",\n"
	       "          \"type\": \"array\",\n          \"uniqueItems\": true,\n          \"items\": {\n            \"type\": \"string\"\n"
	       "          }\n        }\n      },\n      \"allOf\": [");
	for (i = 0; i < ICODE_LEN(icode_registries); i++) {
		const char *name = icode_registries[i].name;
		size_t k;
		if (strncmp(name, "os-", 3))
			continue;
		printf("%s\n        {\n          \"if\": {\n            \"properties\": {\n              \"name\": {\n                \"const\": ",
			name == icode_registries[0].name ? "" : "");
		icode_json_quote(stdout, name + 3);
		printf("\n              }\n            }\n          },\n          \"then\": {\n            \"properties\": {\n"
		       "              \"flags\": {\n                \"items\": {\n                  \"enum\": [");
		for (k = 0; k < icode_registries[i].n; k++) {
			printf("%s\n                    ", k ? "," : "");
			icode_json_quote(stdout, icode_registries[i].entries[k].code);
		}
		printf("\n                  ]\n                }\n              }\n            }\n          }\n        }");
	}
	printf("\n      ]\n    }\n  }\n}\n");
}

static char *read_all(FILE *f, size_t *len)
{
	size_t cap = 4096, n = 0;
	char *buf = malloc(cap);
	while (buf) {
		size_t got = fread(buf + n, 1, cap - n - 1, f);
		n += got;
		if (got == 0)
			break;
		if (n + 1 == cap) {
			char *more = cap > (1 << 24) ? NULL : realloc(buf, cap * 2);
			if (!more) {
				free(buf);
				return NULL;
			}
			buf = more;
			cap *= 2;
		}
	}
	if (buf) {
		buf[n] = 0;
		*len = n;
	}
	return buf;
}

int main(int argc, char **argv)
{
	char list[256], msg[2048], *text;
	size_t len = 0;
	icode_settings s;
	int rc, i;
	names(list, sizeof list);
	if (argc > 1 && (!strcmp(argv[1], "-h") || !strcmp(argv[1], "--help"))) {
		printf(usage, list);
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "--version")) {
		printf("%d\n", ICODE_VERSION);
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "--schema")) {
		schema();
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "--list")) {
		const icode_entry *e;
		size_t k, n = argc == 3 ? icode_registry(argv[2], &e) : 0;
		if (!n) {
			fprintf(stderr, "icode2json: --list needs one of: %s\n", list);
			return 1;
		}
		for (k = 0; k < n; k++)
			printf("%s\t%s\n", e[k].code, e[k].name);
		return 0;
	}
	if (argc > 1 && argv[1][0] == '-' && argv[1][1]) {
		fprintf(stderr, "icode2json: unknown option %s\n", argv[1]);
		return 1;
	}
	if (argc > 1) {
		for (i = 1; i < argc; i++)
			len += strlen(argv[i]) + 1;
		text = malloc(len + 1);
		if (text) {
			text[0] = 0;
			for (i = 1; i < argc; i++) {
				strcat(text, argv[i]);
				strcat(text, " ");
			}
		}
	} else
		text = read_all(stdin, &len);
	if (!text) {
		fprintf(stderr, "icode2json: could not read the code\n");
		return 1;
	}
	rc = icode_decode(text, &s, msg, sizeof msg);
	free(text);
	if (rc != ICODE_OK) {
		fprintf(stderr, "icode2json: %s\n", msg);
		return rc;
	}
	if (*msg) {
		char *line = msg, *nl;
		do {
			nl = strchr(line, '\n');
			if (nl)
				*nl = 0;
			fprintf(stderr, "icode2json: %s\n", line);
			line = nl + 1;
		} while (nl);
	}
	icode_json_write(stdout, &s, 1);
	return ferror(stdout) || fflush(stdout) ? 1 : 0;
}
