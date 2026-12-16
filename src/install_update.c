/**
  install_update.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 13, 2026
  SPDX-License-Identifier: GPL-2.0-only

  install-update PACKAGE VERSION SIGNATURE: what Vigia runs through pkexec, as root, to install
  the version it offered (update.c). VERSION is that version as the package's Version field
  writes it; SIGNATURE is the base64 text of the package's .sigv2 (signature.c). The package
  Vigia downloaded and checked lies in the user's own folder, where any program of the user could
  replace it while the administrator password is asked for, and apt-get opening it there would
  install what the signature never covered. So it is first copied, without following a symbolic
  link, into a new folder under /var/cache that only root can write; the signature is checked on
  that copy and for VERSION, the copy must say it is Vigia's own package of that VERSION, and only
  then apt-get installs it. The copy and its folder are deleted at the end, whatever happened.
  Nothing in the environment or on the command line changes that folder, the programs it runs or
  the keys: the self-test uses a build of its own (INSTALL_UPDATE_TEST), never installed.
  Exit status: 0 installed; 1 apt-get failed, or another error; WRONG_CALL (2) for wrong
  arguments or when not run as root; PACKAGE_REFUSED (3) when the package is refused.
**/

#include "vigia.h"

#include <fcntl.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef INSTALL_UPDATE_TEST
/* the self-test's build: run by the user, in a folder of stand-ins for dpkg-deb and apt-get */
#define PRIVATE_PARENT  "."
#define DPKG_DEB        "./dpkg-deb"
#define APT_GET         "./apt-get"
#define NEEDS_ROOT      FALSE
#else
#define PRIVATE_PARENT  "/var/cache"        /* only root can write there */
#define DPKG_DEB        "/usr/bin/dpkg-deb"
#define APT_GET         "/usr/bin/apt-get"
#define NEEDS_ROOT      TRUE
#endif

#define MAX_PACKAGE     (256 * 1024 * 1024)    /* far above Vigia's package; a huge file cannot fill the disk */

/* The plain file at path (not a symbolic link, a device or a pipe) copied into dir; NULL when it
 * cannot be. */
static char* copyPackage(const char* path, const char* dir)
{
	char* copy = g_build_filename(dir, "vigia.deb", NULL);
	int in = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC), out = -1;
	struct stat st;
	char buf[65536];
	gssize n = 0;
	gsize total = 0;
	gboolean ok = in >= 0 && fstat(in, &st) == 0 && S_ISREG(st.st_mode)
	              && (out = open(copy, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600)) >= 0;

	while (ok && (n = read(in, buf, sizeof buf)) > 0)
		ok = (total += n) <= MAX_PACKAGE && write(out, buf, n) == n;
	ok = ok && n == 0;
	if (in >= 0) close(in);
	if (out >= 0 && close(out) != 0) ok = FALSE;
	if (!ok)
	{
		if (out >= 0) g_unlink(copy);
		g_free(copy);
		return NULL;
	}
	return copy;
}

static gboolean run(const char* const* argv, char** out)
{
	int status = 0;
	return g_spawn_sync(NULL, (char**)argv, NULL, out ? G_SPAWN_STDERR_TO_DEV_NULL : G_SPAWN_DEFAULT,
	                    NULL, NULL, out, NULL, &status, NULL)
	       && g_spawn_check_wait_status(status, NULL);
}

/* Whether a package says it is Vigia's, of that version (its Package and Version fields): a
 * signed package of another program, or an older release, is not installed by this one. */
static gboolean isVigia(const char* deb, const char* version)
{
	const char* argv[] = { DPKG_DEB, "--field", deb, "Package", "Version", NULL };
	char* want = g_strdup_printf("Package: vigia\nVersion: %s", version);
	char* out = NULL;
	gboolean ok = run(argv, &out) && !strcmp(g_strstrip(out), want);
	g_free(want);
	g_free(out);
	return ok;
}

int main(int argc, char** argv)
{
	char *dir = NULL, *copy = NULL;
	int rc = PACKAGE_REFUSED;

	if (argc != 4)
	{
		fprintf(stderr, "usage: install-update PACKAGE VERSION SIGNATURE (run by Vigia through pkexec)\n");
		return WRONG_CALL;
	}
	if (NEEDS_ROOT && geteuid() != 0)
	{
		fprintf(stderr, "install-update: it installs a package, so it runs as root (Vigia starts it with pkexec)\n");
		return WRONG_CALL;
	}
	umask(077);
	dir = g_build_filename(PRIVATE_PARENT, "vigia-update-XXXXXX", NULL);
	if (!mkdtemp(dir)) { perror("install-update"); g_free(dir); return 1; }
	if (!(copy = copyPackage(argv[1], dir)))
		fprintf(stderr, "install-update: %s is not a plain file that can be read\n", argv[1]);
	else if (!fileSigned(copy, argv[2], argv[3]))
		fprintf(stderr, "install-update: the signature is not of this package and version %s\n", argv[2]);
	else if (!isVigia(copy, argv[2]))
		fprintf(stderr, "install-update: the package is not Vigia %s\n", argv[2]);
	else
	{
		const char* apt[] = { APT_GET, "install", "-y", copy, NULL };
		rc = run(apt, NULL) ? 0 : 1;
	}
	if (copy) g_unlink(copy);
	g_rmdir(dir);
	g_free(copy);
	g_free(dir);
	return rc;
}
