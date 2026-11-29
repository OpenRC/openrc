#include <einfo.h>
#include <errno.h>
#include <getopt.h>
#include <rc.h>
#include <queue.h>
#include <string.h>
#include <ctype.h>

#include "_usage.h"
#include "helpers.h"

const char *applet;
const char *extraopts;
const char *usagestring = "rc-environ [-s <service> ...] [-r <runlevel> ...] [-en0]\n";
const char getoptstring[] = "ens:r:0" getoptstring_COMMON;
const struct option longopts[] = {
	{ "export",          no_argument, NULL, 'e' },
	{ "no-escape",       no_argument, NULL, 'n' },
	{ "null",            no_argument, NULL, '0' },
	{ "service",   required_argument, NULL, 's' },
	{ "runlevel",  required_argument, NULL, 'r' },
	longopts_COMMON
};

const char *const longopts_help[] = {
	"Prepend \"export\" to printed variables",
	"Do not perform shell sensitive escape on variable values",
	"End each output line with NUL, not newline",
	"Add service to the list of environments to print",
	"Add services in runlevel to the list of environments to print",
	longopts_help_COMMON
};

static int
set_environment(const char *service, char *vars[])
{
	RC_DEPTREE *deptree = _rc_deptree_load(0, NULL);
	RC_STRINGLIST *reexports = rc_deptree_depend(deptree, service, "reexport");
	RC_STRING *reexport;

	if (!(rc_service_state(service) & RC_SERVICE_STARTING)) {
		eerror("service %s is not in the starting state", service);
		return 1;
	}

	for (const char *var; (var = *vars); vars++) {
		size_t name_len = strcspn(var, "=");

		TAILQ_FOREACH(reexport, reexports, entries) {
			const char *value;

			if (strncmp(reexport->value, var, name_len) != 0)
				continue;
			if (var[name_len] == '=')
				rc_service_putenv(service, var);
			else if ((value = getenv(var)))
				rc_service_setenv(service, var, value);
			else
				ewarn("'%s' is not in the environment, skipping", var);
			goto next;
		}

		ewarn("service %s does not reexport %.*s, skipping", service, (int)name_len, var);
next:;
	}

	rc_stringlist_free(reexports);
	rc_deptree_free(deptree);
	return 0;
}

static void escape_variable(const char *value) {
	char ch;

	printf("$'");
	for (const char *p = value; *p; p++) {
		switch ((ch = *p)) {
		case '\a': ch = 'a'; break;
		case '\b': ch = 'b'; break;
		case '\f': ch = 'f'; break;
		case '\n': ch = 'n'; break;
		case '\r': ch = 'r'; break;
		case '\t': ch = 't'; break;
		case '\v': ch = 'v'; break;
		/* \e is non-standard. */
		case 0x1b: ch = 'e'; break;
		case '"':
		case '\'':
		case '\\':
			break;
		default:
			if (isprint((unsigned char)ch))
				putchar(ch);
			else
				printf("\\x%hhx", ch);
			continue;
		}
		printf("\\%c", ch);
	}
	printf("\'");
}

static bool print_only(const char *value)
{
	for (const char *p = value; *p; p++)
		if (!isprint((unsigned char)*p) || *p == '\\')
			return false;
	return true;
}

static int
print_environment(RC_STRINGLIST *services, bool escape, bool export, char sep)
{
	RC_DEPTREE *deptree = _rc_deptree_load(0, NULL);
	RC_STRING *service;
	char *value = NULL;
	int ret = 0;

	if (!services)
		services = rc_services_in_state(RC_SERVICE_STARTED);

	TAILQ_FOREACH(service, services, entries) {
		RC_STRINGLIST *reexports = rc_deptree_depend(deptree, service->value, "reexport");
		RC_STRING *reexport;

		TAILQ_FOREACH(reexport, reexports, entries) {
			if (rc_service_getenv(service->value, reexport->value, &value) == -1) {
				ewarn("%s: failed to read variable '%s' for '%s': %s",
					applet, reexport->value, service->value, strerror(errno));
				ret = 1;
				continue;
			}

			if (export)
				fputs("export ", stdout);
			printf("%s=", reexport->value);
			if (!escape)
				fputs(value, stdout);
			else if (!print_only(value))
				escape_variable(value);
			else
				printf("'%s'", value);
			fputc(sep, stdout);
		}

		rc_stringlist_free(reexports);
	}

	free(value);
	rc_deptree_free(deptree);
	return ret;
}

int main(int argc, char **argv) {
	RC_STRINGLIST *services = NULL, *in_runlevel;
	bool export = false, escape = true;
	char sep = '\n';

	for (int opt; (opt = getopt_long(argc, argv, getoptstring, longopts, NULL)) != -1;) {
		switch (opt) {
		case 'e': export = true; break;
		case 'n': escape = false; break;
		case '0': sep = '\0'; break;
		case 'r':
			if (!services)
				services = rc_stringlist_new();
			in_runlevel = rc_services_in_runlevel(optarg);
			TAILQ_CONCAT(services, in_runlevel, entries);
			rc_stringlist_free(in_runlevel);
			break;
		case 's':
			if (!services)
				services = rc_stringlist_new();
			rc_stringlist_addu(services, optarg);
			break;
		case_RC_COMMON_GETOPT
		}
	}

	argc -= optind;
	argv += optind;

	if (!argc)
		return print_environment(services, escape, export, sep);

	return set_environment(argv[0], &argv[1]);
}
