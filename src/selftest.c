/**
  selftest.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  vigia --selftest=LOG: checks with throw-away files in a temporary folder, never touching the
  user's settings. First without a window: the interface texts (every one in the three languages,
  with the same placeholders), the document's addresses and what it may reach, reading and writing
  (BOM, line endings, encodings, links, permissions), deleting a folder with a link in it, profile
  names, [[name]] links, the pictures of an exported page, versions, releases, the signature
  (only good for this program, the version offered and the package's bytes) and how an update is
  installed (from a copy only root can write, checked there, of the version offered, by a helper
  that needs root; its test build runs here). Then the real window with the editor page: no access
  key twice in a menu, and a document with a script, an event handler and a picture is loaded,
  shown in the GitHub view (nothing of the document runs), saved byte for byte, changed on disk by
  "another program" (a new file renamed over it) and reloaded, exported to HTML and converted to
  text; its page's process is ended, and the document comes back in a new one. A save over a file
  changed on disk asks, and Escape there neither writes nor reloads. Last, a file and a folder
  deleted in the Files panel take their tabs (unsaved, or still waiting for their page) and their
  places in Favourites and Open recent with them, and no autosave brings them back. It needs a
  display (xvfb-run). The exit code is the number of failures.
**/

#include "vigia.h"

#include <glib/gstdio.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static FILE* gLog;
static int gFails, gCount;
static char* gTmp;
static char* gJsText;                   /* the page's last answer */

static void check(const char* what, gboolean ok)
{
	gCount++;
	if (!ok) gFails++;
	fprintf(gLog, "%s  %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok && gJsText) fprintf(gLog, "      the page said: %.300s\n", gJsText);
	fflush(gLog);
}

static gboolean same(const char* a, const char* b)
{
	return g_strcmp0(a, b) == 0;
}

static char* tmpPath(const char* name)
{
	return g_build_filename(gTmp, name, NULL);
}

static void put(const char* name, const char* text)
{
	char* p = tmpPath(name);
	char* dir = g_path_get_dirname(p);
	g_mkdir_with_parents(dir, 0755);
	g_file_set_contents(p, text, -1, NULL);
	g_free(dir);
	g_free(p);
}

static char* get(const char* name)
{
	char* p = tmpPath(name);
	char* t = NULL;
	g_file_get_contents(p, &t, NULL, NULL);
	g_free(p);
	return t;
}

/* ------------------------------------------------------------------ without a window */

static void texts(void)
{
	int bad = 0;
	char* m;
	for (int id = 0; id < S_COUNT; id++)
	{
		const char* en;
		gLang = LANG_EN;
		en = T(id);
		for (int l = 0; l < LANG_COUNT; l++)
		{
			gLang = l;
			if (!*T(id) || !placeholdersMatch(en, T(id))) { bad++; fprintf(gLog, "      text %d, language %d\n", id, l); }
		}
	}
	gLang = LANG_EN;
	check("every text in the three languages, with the same placeholders", bad == 0);
	{
		char* t = TR(S_OF_COUNT, "2", "5");
		check("placeholders filled in", same(t, "2 of 5"));
		g_free(t);
	}
	m = menuText(S_FILE);
	check("a menu text without its access key", same(m, "File"));
	g_free(m);
	gLang = LANG_JA;
	m = menuText(S_FILE);
	check("the Japanese access key \"(_F)\" left out too", !strstr(m, "(") && !strchr(m, '_') && *m);
	g_free(m);
	gLang = LANG_EN;
}

static void addresses(void)
{
	char* u = docUrl("/home/a b/\xC3\xB1" "and\xC3\xBA/c#1.md");
	char* back = docPathFromUrl(u);
	char* base = docBase("/home/a b/doc.md");
	char* dots = docPathFromUrl("vigia-doc://doc/home/x/../y/./p.png?v=1#top");
	char* slash = docPathFromUrl("vigia-doc://doc/home/a%2F..%2F..%2Fetc/passwd");

	check("a path as a page address and back", same(u, "vigia-doc://doc/home/a%20b/%C3%B1and%C3%BA/c%231.md") && same(back, "/home/a b/\xC3\xB1" "and\xC3\xBA/c#1.md"));
	check("the document's folder as the page base", same(base, "vigia-doc://doc/home/a%20b/"));
	check("dots resolved, query and anchor dropped", same(dots, "/home/y/p.png"));
	check("a slash hidden in an escape is refused", slash == NULL);
	check("other addresses are not documents", !docPathFromUrl("https://doc/x") && !docPathFromUrl("vigia-app://app/index.html"));
	check("inside a folder, not beside it", pathInside("/a/b/c", "/a/b") && pathInside("/a/b", "/a/b/") && !pathInside("/a/bc", "/a/b") && pathInside("/x", "/"));
	check("kinds of files", isPicture("a.PNG") && !isPicture("a.png.exe") && isMarkdown("x.markdown") && isMarkdown("n.txt")
	      && isViewable("f.pdf") && !isViewable("s.sh") && same(mimeFor("x.svg"), "image/svg+xml"));
	g_free(u); g_free(back); g_free(base); g_free(dots); g_free(slash);
}

static void reach(void)
{
	GPtrArray* roots = listNew();
	char *doc = tmpPath("notes/sub/doc.md"), *sib = tmpPath("notes/sub/pic.png"), *up = tmpPath("notes/other.md");
	char *out = tmpPath("elsewhere/secret.md"), *root = tmpPath("notes"), *link = tmpPath("notes/sub/link.md");

	put("notes/sub/doc.md", "x");
	put("notes/other.md", "x");
	put("elsewhere/secret.md", "x");
	check("a link made for the next check", symlink(out, link) == 0);
	check("a document reaches its own folder", mayReach(sib, doc, roots));
	check("not the folder above when no panel folder holds it", !mayReach(up, doc, roots));
	g_ptr_array_add(roots, g_strdup(root));
	check("every panel folder it is inside", mayReach(up, doc, roots) && !mayReach(out, doc, roots));
	check("a link out of the folder does not carry the reach", !mayReach(link, doc, roots));
	check("an untitled document reaches nothing", !mayReach(sib, NULL, roots));
	g_free(doc); g_free(sib); g_free(up); g_free(out); g_free(root); g_free(link);
	g_ptr_array_unref(roots);
}

static void readWrite(void)
{
	char *p = tmpPath("rw/crlf.md"), *q = tmpPath("rw/target.md"), *l = tmpPath("rw/link.md");
	TextForm form = { FALSE, FALSE, FALSE };
	char *t, *raw, *ends;
	GStatBuf st;
	gsize len = 0;

	put("rw/crlf.md", "\xEF\xBB\xBF# T\r\n\r\nline\r\n");
	t = readDocument(p, &form, NULL);
	check("a BOM and CRLF are noted, the text read without the BOM", form.bom && form.crlf && form.utf8 && same(t, "# T\r\n\r\nline\r\n"));
	writeDocument(p, "# T\n\nnew line\n", t, form.bom, form.crlf, NULL);
	g_file_get_contents(p, &raw, &len, NULL);
	check("written back with its BOM and CRLF", len >= 3 && same(raw, "\xEF\xBB\xBF# T\r\n\r\nnew line\r\n"));
	g_free(raw); g_free(t);
	put("rw/bad.md", "caf\xE9\n");
	{
		char* b = tmpPath("rw/bad.md");
		t = readDocument(b, &form, NULL);
		check("a byte that is not UTF-8 becomes U+FFFD, and the file is told apart", same(t, "caf\xEF\xBF\xBD\n") && !form.utf8);
		g_free(t);
		g_file_set_contents(b, "\xFF\xFE" "a\0\n\0", 6, NULL);
		t = readDocument(b, &form, NULL);
		check("UTF-16 with a BOM is read, and told apart too", same(t, "a\n") && !form.utf8);
		g_free(t); g_free(b);
	}
	put("rw/target.md", "a\n");
	g_chmod(q, 0640);
	check("a link made for the next check", symlink(q, l) == 0);
	writeDocument(l, "b\n", NULL, FALSE, FALSE, NULL);
	t = get("rw/target.md");
	check("a link is written where it points and stays a link", same(t, "b\n") && g_file_test(l, G_FILE_TEST_IS_SYMLINK));
	check("the file keeps its permissions", g_stat(q, &st) == 0 && (st.st_mode & 0777) == 0640);
	ends = withEndings("a\r\nb\nc", NULL, TRUE);
	check("line endings made uniform", same(ends, "a\r\nb\r\nc"));
	g_free(ends);
	ends = withEndings("a\nX\nc\nd\n", "a\r\nb\nc\nd\r\n", FALSE);
	check("a file that mixes line endings keeps them where nothing changed", same(ends, "a\r\nX\nc\nd\r\n"));
	g_chmod(q, 0444);
	if (geteuid() == 0) fprintf(gLog, "skip  a read-only file: the self-test runs as root\n");
	else
	{
		gboolean ok = writeDocument(q, "c\n", NULL, FALSE, FALSE, NULL);
		char* now = get("rw/target.md");
		check("a read-only file is not written over", !ok && same(now, "b\n"));
		g_free(now);
	}
	g_chmod(q, 0644);
	g_free(ends); g_free(t); g_free(p); g_free(q); g_free(l);
	{
		char* dir = tmpPath("rw");
		char* u1 = uniqueName(dir, "target", ".md");
		char* u2 = uniqueName(dir, "fresh", ".md");
		check("a free name beside the taken one", g_str_has_suffix(u1, "/target (2).md") && g_str_has_suffix(u2, "/fresh.md"));
		g_free(u1); g_free(u2); g_free(dir);
	}
}

static void deleting(void)
{
	char *dir = tmpPath("tree"), *out = tmpPath("outside"), *link = tmpPath("tree/sub/link"), *kept = tmpPath("outside/kept.md");

	put("tree/sub/a.md", "a");
	put("outside/kept.md", "kept");
	check("a link made for the next check", symlink(out, link) == 0);
	check("a folder is deleted with what it holds, and not what a link in it points to",
	      deleteTree(dir, NULL) && !g_file_test(dir, G_FILE_TEST_EXISTS) && g_file_test(kept, G_FILE_TEST_EXISTS));
	g_free(dir); g_free(out); g_free(link); g_free(kept);
}

static void profiles(void)
{
	char *a = profileKey("My notes"), *b = profileKey("\xE4\xBB\x95\xE6\xA7\x98"), *c = profileKey("\xE8\xA8\xAD\xE8\xA8\x88");
	check("profile names: letters, digits and _, told apart in any alphabet", same(a, "My_notes") && !same(b, c) && !strchr(b, '\xE4'));
	g_free(a); g_free(b); g_free(c);
}

static void wiki(void)
{
	GPtrArray* roots = listNew();
	char *k1 = wikiKey("  Caf\xC3\xA9.MD#Intro|alias "), *k2 = wikiKey("Cafe\xCC\x81");
	char *dir = tmpPath("w/a/b"), *r, *f;

	check("a name without extension, heading, case or accent form", same(k1, "caf\xC3\xA9") && same(k2, "caf\xC3\xA9"));
	put("w/a/b/doc.md", "x");
	put("w/a/b/target.md", "near");
	put("w/z/Target.md", "far");
	put("w/a/img/pic.png", "png");
	put("w/.hidden/target.md", "hidden");
	g_ptr_array_add(roots, tmpPath("w"));
	r = wikiResolve("target", dir, roots);
	check("[[target]]: the nearest file to the document", r && g_str_has_suffix(r, "/w/a/b/target.md"));
	g_free(r);
	r = wikiResolve("nothing", dir, roots);
	check("[[nothing]]: no file", r == NULL);
	f = wikiFindFile("pic.png", dir, roots);
	check("![[pic.png]] found in the open folders", f && g_str_has_suffix(f, "/w/a/img/pic.png"));
	g_free(f);
	f = wikiFindFile("img/pic.png", dir, roots);
	check("![[img/pic.png]] by the end of its path", f && g_str_has_suffix(f, "/img/pic.png"));
	g_free(f);
	g_free(k1); g_free(k2); g_free(dir);
	g_ptr_array_unref(roots);
}

static void embedding(void)
{
	char* png = tmpPath("e/p.png");
	char* url = docUrl(png);
	char* body;
	char* out;
	GPtrArray* roots = listNew();

	put("e/p.png", "PNGDATA");
	body = g_strdup_printf("<p><img src=\"%s\" alt=\"a\"><img src=\"https://example.com/x.png\"><img src=\"vigia-doc://doc/none.png\"></p>", url);
	out = embedPictures(body, NULL, roots);
	check("a local picture is written into the exported page", strstr(out, "src=\"data:image/png;base64,UE5HREFUQQ==\"") != NULL);
	{
		/* formulas need no network either: KaTeX's sheet goes in with its twenty fonts */
		char* k = katexInline(NULL);
		int fonts = 0;
		for (const char* p = k; p && (p = strstr(p, "url(data:font/woff2;base64,")); p++) fonts++;
		check("an exported page carries KaTeX's stylesheet with its fonts inside", k && fonts == 20 && !strstr(k, "url(fonts/"));
		g_free(k);
	}
	check("pictures from the web and missing ones keep their address",
	      strstr(out, "src=\"https://example.com/x.png\"") && strstr(out, "src=\"vigia-doc://doc/none.png\""));
	g_free(out); g_free(body); g_free(url); g_free(png);
	g_ptr_array_unref(roots);
}

static void versions(void)
{
	check("versions compared by number", versionNewer("v3.10.0", "3.9.9") && !versionNewer("3.6.0", "3.6") && !versionNewer("x", "1.0"));
	check("version.h agrees with itself", versionCmp(VIGIA_VERSION_STR, itos(VIGIA_VER_MAJOR)) >= 0 && versionValid(VIGIA_VERSION_STR));
}

/* real signatures by the first release key: of a text, and of a package of version 0.0.1 */
static const char SIGNED_TEXT[] = "release signature self-test";
static const char TEXT_SIG[] = "HaLluI+PRtEKtKsdaz1kJSJrVOsOJ60e+t56kN1xFf+7WCYqiqP9QxSjo5hc6QY8LYybYEDxsqvATYyZVw3gJQ==";
static const char PACKAGE[] = "selftest\n";
static const char PACKAGE_HASH[] = "107b87b724478f9e49e8d27cb81c2df60c5d1390730529ce1352d88216ffaedd";
static const char PACKAGE_SIG[] = "IWl8a4l62+MUS5TC2eX5t8N/NLaQNhNNxpj7IUVj4PuyRlYvFpOtaslxMa8G7XOWjTg6Y1BkrhV1fvlvYm83oQ==";

static gboolean lineSigned(const char* line)
{
	return releaseSigned((const guint8*)line, strlen(line), PACKAGE_SIG);
}

static void signatures(void)
{
	const char* data = SIGNED_TEXT;
	char* changed = g_strdup(data);
	char* oneLine = g_strconcat(TEXT_SIG, "\n", NULL);
	gsize n = strlen(data);
	char* deb = debAssetName("9.9.9");
	char* file = tmpPath("signed-package");
	char* line = releaseManifest((const guint8*)PACKAGE, strlen(PACKAGE), "0.0.1");
	char* right = g_strconcat("vigia-linux 0.0.1 ", PACKAGE_HASH, NULL);
	char* program = g_strconcat("vigia-windows 0.0.1 ", PACKAGE_HASH, NULL);
	char* version = g_strconcat("vigia-linux 0.0.2 ", PACKAGE_HASH, NULL);
	char* hash = g_strdup(right);
	char* ended = g_strconcat(right, "\n", NULL);
	char* cut = g_strndup(PACKAGE_SIG, strlen(PACKAGE_SIG) - 4);
	char* half = g_strndup(PACKAGE_SIG, 44);
	char* twice = g_strconcat(PACKAGE_SIG, "\n", PACKAGE_SIG, NULL);
	const char* malformed[] = { "", "\n", "not base64!", cut, half, twice };
	gboolean refusedAll = TRUE;

	changed[0] ^= 1;
	check("a release's signature: exactly those bytes, by its own key",
	      releaseSigned((const guint8*)data, n, oneLine) && !releaseSigned((const guint8*)changed, n, TEXT_SIG)
	      && signatureValid((const guint8*)data, n, TEXT_SIG, RELEASE_KEYS[0])
	      && !signatureValid((const guint8*)data, n, TEXT_SIG, RELEASE_KEYS[1]));
	hash[strlen(hash) - 1] ^= 1;
	check("what is signed of a package: the program, the version and its SHA-256, in one line", same(line, right));
	check("a package's signature is good for that line only: not for another program, version or hash",
	      lineSigned(right) && !lineSigned(program) && !lineSigned(version) && !lineSigned(hash) && !lineSigned(ended));
	g_file_set_contents(file, PACKAGE, -1, NULL);
	check("a downloaded package: signed as the version offered, and not as another one",
	      fileSigned(file, "0.0.1", PACKAGE_SIG) && !fileSigned(file, "0.0.2", PACKAGE_SIG) && !fileSigned(file, NULL, PACKAGE_SIG)
	      && !fileSigned(file, "0.0.1", TEXT_SIG) && !fileSigned(file, "0.0.1", "") && !fileSigned(file, "0.0.1", NULL));
	for (gsize i = 0; i < G_N_ELEMENTS(malformed); i++)
		if (fileSigned(file, "0.0.1", malformed[i])) refusedAll = FALSE;
	check("an empty, cut, doubled or malformed signature file is refused", refusedAll);
	g_file_set_contents(file, "Selftest\n", -1, NULL);
	check("a downloaded package with other bytes is refused", !fileSigned(file, "0.0.1", PACKAGE_SIG));
	check("no signature, or nonsense, is refused", !releaseSigned((const guint8*)data, n, "") && !releaseSigned((const guint8*)data, n, NULL)
	      && !releaseSigned((const guint8*)data, n, "not base64!"));
	check("the package name of a version", g_str_has_prefix(deb, "vigia_9.9.9_") && g_str_has_suffix(deb, ".deb"));
	g_free(changed); g_free(oneLine); g_free(deb); g_free(file); g_free(line);
	g_free(right); g_free(program); g_free(version); g_free(hash); g_free(ended);
	g_free(cut); g_free(half); g_free(twice);
}

static gboolean exitedWith(int status, int code)
{
	return WIFEXITED(status) && WEXITSTATUS(status) == code;
}

static gboolean holds(const char* data, gsize len, const char* s)
{
	gsize n = strlen(s);
	for (gsize i = 0; i + n <= len; i++)
		if (!memcmp(data + i, s, n)) return TRUE;
	return FALSE;
}

/* The helper installCommand names; with test, its test build beside it, which make check builds
 * and the package does not carry. NULL when there is none. */
static char* helperPath(gboolean test)
{
	char** argv = installCommand("", "", "");
	char* path = test ? g_strconcat(argv[1], "-test", NULL) : g_strdup(argv[1]);
	g_strfreev(argv);
	if (!g_file_test(path, G_FILE_TEST_IS_EXECUTABLE)) { g_free(path); path = NULL; }
	return path;
}

/* The command that installs an update, as Vigia builds it but with helper and without pkexec,
 * run in a folder of stand-ins (the test build takes its programs and its new folder from there):
 * dpkg-deb says the package is "<name> <version>" of fields, apt-get notes what it was handed.
 * *status is its wait status. That note ("<sha256> <mode of its folder> <path>"), or NULL when
 * apt-get was not run. */
static char* install(const char* helper, const char* deb, const char* version, const char* fields, int* status)
{
	char* bin = tmpPath("stand-ins");
	char* log = g_build_filename(bin, "apt-get.log", NULL);
	char* apt = g_build_filename(bin, "apt-get", NULL);
	char* dpkg = g_build_filename(bin, "dpkg-deb", NULL);
	char* says = g_strdup_printf("#!/bin/sh\nprintf 'Package: %%s\\nVersion: %%s\\n' %s\n", fields);
	char** argv = installCommand(deb, version, PACKAGE_SIG);
	char* got = NULL;

	g_mkdir_with_parents(bin, 0700);
	g_file_set_contents(apt, "#!/bin/sh\nfor f; do :; done\n"
	                    "echo \"$(sha256sum < \"$f\" | cut -c1-64) $(stat -c %a \"$(dirname \"$f\")\") $(readlink -f \"$f\")\" > apt-get.log\n",
	                    -1, NULL);
	g_file_set_contents(dpkg, says, -1, NULL);
	g_chmod(apt, 0755);
	g_chmod(dpkg, 0755);
	g_unlink(log);
	g_free(argv[1]);
	argv[1] = g_strdup(helper);
	*status = -1;
	g_spawn_sync(bin, argv + 1, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, NULL, NULL, status, NULL);
	if (g_file_get_contents(log, &got, NULL, NULL)) g_strstrip(got);
	g_strfreev(argv);
	g_free(says); g_free(dpkg); g_free(apt); g_free(log); g_free(bin);
	return got;
}

/* Whether the test build left no folder of its own behind (it makes them where it runs). */
static gboolean nothingLeft(void)
{
	char* bin = tmpPath("stand-ins");
	GDir* d = g_dir_open(bin, 0, NULL);
	const char* name;
	gboolean clean = d != NULL;

	while (d && (name = g_dir_read_name(d))) clean = clean && !g_str_has_prefix(name, "vigia-update-");
	if (d) g_dir_close(d);
	g_free(bin);
	return clean;
}

/* Whether the helper refused the package (exit 3), installed nothing and left nothing behind. */
static gboolean refused(const char* helper, const char* deb, const char* version, const char* fields)
{
	int status;
	char* got = install(helper, deb, version, fields, &status);
	gboolean ok = !got && exitedWith(status, PACKAGE_REFUSED) && nothingLeft();
	g_free(got);
	return ok;
}

/* What runs as root installs the bytes that were signed, of the version Vigia offered: a copy it
 * made in a new folder only root can write, checked there. A package changed after Vigia checked
 * it (while the password is asked for), a link put in its place, or another signed release, is
 * refused. The installed helper is run only as the user (it must refuse at once) and read; the
 * rest runs its test build. */
static void installing(void)
{
	char* deb = tmpPath("vigia_0.0.1_amd64.deb");
	char* signedDeb = tmpPath("signed.deb");
	char* link = tmpPath("link.deb");
	char* own = tmpPath("stand-ins/vigia-update-");
	char* changed = g_strdup(PACKAGE);
	char* sigLine = g_strconcat(PACKAGE_SIG, "\n", NULL);
	char** argv = installCommand(deb, "0.0.1", sigLine);
	char* helper = helperPath(FALSE);
	char* test = helperPath(TRUE);
	char *got, **parts, *bytes = NULL;
	gsize n = 0;
	int status = -1;
	gboolean ok;

	check("Vigia hands install-update the version it offered, as the package's Version field writes it",
	      g_strv_length(argv) == 5 && same(argv[0], "pkexec") && g_str_has_suffix(argv[1], "/libexec/vigia/install-update")
	      && same(argv[2], deb) && same(argv[3], "0.0.1") && same(argv[4], PACKAGE_SIG));
	g_file_set_contents(deb, PACKAGE, -1, NULL);

	if (geteuid() == 0) fprintf(gLog, "skip  install-update run by a user: the self-test runs as root\n");
	else
	{
		const char* right[] = { helper, deb, "0.0.1", PACKAGE_SIG, NULL };
		const char* old[] = { helper, deb, PACKAGE_SIG, NULL };   /* a call without the version */
		int other = -1;
		ok = helper && g_spawn_sync(NULL, (char**)right, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		                            NULL, NULL, NULL, NULL, &status, NULL)
		     && g_spawn_sync(NULL, (char**)old, NULL, G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		                     NULL, NULL, NULL, NULL, &other, NULL);
		check("install-update runs only as root and called with the version: otherwise it ends at once (exit 2)",
		      ok && exitedWith(status, WRONG_CALL) && exitedWith(other, WRONG_CALL));
	}
	check("the installed install-update makes its folder under /var/cache and runs /usr/bin's dpkg-deb and apt-get, "
	      "nothing of its test build",
	      helper && g_file_get_contents(helper, &bytes, &n, NULL) && holds(bytes, n, "/var/cache")
	      && holds(bytes, n, "vigia-update-XXXXXX") && holds(bytes, n, "/usr/bin/dpkg-deb") && holds(bytes, n, "/usr/bin/apt-get")
	      && !holds(bytes, n, "./dpkg-deb") && !holds(bytes, n, "./apt-get"));

	if (!test) fprintf(gLog, "skip  install-update's test build is not here (make check builds it)\n");
	else
	{
		got = install(test, deb, "0.0.1", "vigia 0.0.1", &status);
		parts = got ? g_strsplit(got, " ", 3) : NULL;
		check("an update is installed from a copy of its own, in a new folder only root can write, deleted afterwards",
		      exitedWith(status, 0) && parts && g_strv_length(parts) == 3 && same(parts[0], PACKAGE_HASH) && same(parts[1], "700")
		      && g_str_has_prefix(parts[2], own) && !g_file_test(parts[2], G_FILE_TEST_EXISTS) && nothingLeft());
		g_strfreev(parts);
		g_free(got);

		changed[0] ^= 1;
		g_file_set_contents(deb, changed, -1, NULL);
		ok = refused(test, deb, "0.0.1", "vigia 0.0.1");
		g_file_set_contents(signedDeb, PACKAGE, -1, NULL);
		ok = ok && symlink(signedDeb, link) == 0 && refused(test, link, "0.0.1", "vigia 0.0.1");
		check("a package changed after Vigia checked it, or a link put in its place, is refused (exit 3): nothing is "
		      "installed, nothing is left", ok);

		g_file_set_contents(deb, PACKAGE, -1, NULL);
		check("a package signed as another version than the one offered is refused (exit 3)",
		      refused(test, deb, "0.0.2", "vigia 0.0.2"));
		check("a signed package older or newer than the version offered, or of another program, is refused (exit 3)",
		      refused(test, deb, "0.0.1", "vigia 0.0.0") && refused(test, deb, "0.0.1", "vigia 0.0.10")
		      && refused(test, deb, "0.0.1", "another 0.0.1"));
	}
	g_strfreev(argv);
	g_free(bytes); g_free(test); g_free(helper); g_free(sigLine); g_free(changed);
	g_free(own); g_free(link); g_free(signedDeb); g_free(deb);
}

static void release(void)
{
	Release* r = releaseParse("{\"tag_name\":\"v9.9.9\",\"html_url\":\"https://example.invalid/r\",\"assets\":["
	                          "{\"name\":\"vigia_9.9.9_amd64.deb\",\"browser_download_url\":\"https://example.invalid/a.deb\"},"
	                          "{\"name\":\"vigia_9.9.9_amd64.deb.sigv2\",\"browser_download_url\":\"https://example.invalid/a.sigv2\"}]}", NULL);
	Release* bad = releaseParse("{\"name\":\"no tag\"}", NULL);

	check("a GitHub release: tag, page and files", r && same(r->tag, "v9.9.9") && same(r->page, "https://example.invalid/r")
	      && same(releaseAsset(r, "vigia_9.9.9_amd64.deb.sigv2"), "https://example.invalid/a.sigv2") && !releaseAsset(r, "other"));
	check("an answer without a tag is not a release", bad == NULL);
	releaseFree(r);
}

static void spelling(void)
{
	JsonArray* a = json_array_new();
	GPtrArray* bad;
	gboolean hasEn = FALSE;
	GPtrArray* tags = spellDictionaries();

	for (guint i = 0; i < tags->len; i++) hasEn |= g_str_has_prefix(tags->pdata[i], "en");
	json_array_add_string_element(a, "house");
	json_array_add_string_element(a, "hosue");
	json_array_add_string_element(a, "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");   /* Japanese */
	json_array_add_string_element(a, "Vigiaword");
	spellAddWord("Vigiaword");
	bad = spellBad(a);
	if (hasEn) check("spelling: a wrong word is marked, a right one, Japanese and an added word are not",
	                 bad->len == 1 && same(bad->pdata[0], "hosue"));
	else fprintf(gLog, "skip  spelling: no English dictionary on this computer\n");
	g_ptr_array_unref(bad);
	g_ptr_array_unref(tags);
	json_array_unref(a);
}

/* ------------------------------------------------------------------ with the window */

typedef gboolean (*Step)(void);
static int gStep;
static int gWaited;
static gboolean gJsDone;

static void gotText(JSCValue* v, gpointer data)
{
	(void)data;
	g_free(gJsText);
	gJsText = v && !jsc_value_is_undefined(v) && !jsc_value_is_null(v) ? jsc_value_to_string(v) : NULL;
	gJsDone = TRUE;
}

static void askPage(const char* body, GVariant* args)
{
	gJsDone = FALSE;
	js(gCur, body, args, gotText, NULL);
}

static const char* DOC =
	"\xEF\xBB\xBF---\r\ntitle: Test\r\n---\r\n\r\n# Heading one\r\n\r\nSome *text* and [[other]].\r\n\r\n"
	"<script>window.pwned = 1;</script>\r\n<img src=\"x\" onerror=\"window.pwned = 2\">\r\n\r\n"
	"![pic](pic.png)\r\n\r\n| a | b |\r\n|---|---|\r\n| 1 | 2 |\r\n";

/* The access keys used twice in a menu; a section belongs to the menu it is in. */
static int keysTwice(GMenuModel* m, guint32* used)
{
	int twice = 0;
	for (int i = 0; i < g_menu_model_get_n_items(m); i++)
	{
		char* label = NULL;
		GMenuModel* part = g_menu_model_get_item_link(m, i, G_MENU_LINK_SECTION);
		GMenuModel* sub = g_menu_model_get_item_link(m, i, G_MENU_LINK_SUBMENU);
		if (g_menu_model_get_item_attribute(m, i, G_MENU_ATTRIBUTE_LABEL, "s", &label))
			for (const char* p = label; (p = strchr(p, '_')); p++)
			{
				if (p[1] == '_') { p++; continue; }
				if (!g_ascii_isalpha(p[1])) continue;
				if (*used & 1u << (g_ascii_toupper(p[1]) - 'A')) { twice++; fprintf(gLog, "      twice: %s\n", label); }
				*used |= 1u << (g_ascii_toupper(p[1]) - 'A');
				break;
			}
		if (part) twice += keysTwice(part, used);
		if (sub) { guint32 own = 0; twice += keysTwice(sub, &own); }
		g_clear_object(&part);
		g_clear_object(&sub);
		g_free(label);
	}
	return twice;
}

static void menuKeys(void)
{
	int twice = 0, keep = gLang;
	for (gLang = 0; gLang < LANG_COUNT; gLang++)
	{
		guint32 used = 0;
		rebuildMenu();
		twice += keysTwice(menuBarModel(), &used);
	}
	gLang = keep;
	rebuildMenu();
	check("menus: no access key twice in a menu, in the three languages", twice == 0);
}

static gboolean stepReady(void)
{
	char* p;
	if (!gCur || !gCur->ready) return FALSE;
	menuKeys();
	put("page/doc.md", DOC);
	{
		/* a real picture of one pixel, so the GitHub view shows it */
		gsize n;
		guchar* png = g_base64_decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNkYAAAAAYAAjCB0C8AAAAASUVORK5CYII=", &n);
		char* f = tmpPath("page/pic.png");
		g_file_set_contents(f, (char*)png, n, NULL);
		g_free(f);
		g_free(png);
	}
	put("page/other.md", "# Other\n");
	g_ptr_array_add(gSet.folders, tmpPath("page"));
	p = tmpPath("page/doc.md");
	docOpen(p, FALSE);
	g_free(p);
	return TRUE;
}

static gboolean stepLoaded(void)
{
	if (!gCur->path || !gCur->diskText) return FALSE;
	check("the page is ready and the document opens in its tab", gCur->ready && g_str_has_suffix(gCur->path, "/page/doc.md"));
	askPage("return mdApp.getMarkdown()", NULL);
	return TRUE;
}

static gboolean stepText(void)
{
	if (!gJsDone) return FALSE;
	check("the editor holds the document", gJsText && strstr(gJsText, "# Heading one") && strstr(gJsText, "title: Test"));
	g_action_change_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "mode"), g_variant_new_int32(MODE_PREVIEW));
	return TRUE;
}

static gboolean stepPreview(void)
{
	if (gWaited < 15) return FALSE;     /* the GitHub view renders, its pictures load */
	askPage("var p = document.getElementById('preview'); return JSON.stringify({ scripts: p.querySelectorAll('script').length, "
	    "handlers: p.innerHTML.indexOf('onerror') >= 0, pwned: window.pwned || 0, h1: (p.querySelector('h1') || {}).textContent, "
	    "wiki: p.querySelectorAll('a.wikilink').length, missing: p.querySelectorAll('a.wikilink.missing').length, "
	    "img: (p.querySelector('img[alt=pic]') || {}).src, table: p.querySelectorAll('table td').length })", NULL);
	return TRUE;
}

static gboolean stepPreviewChecked(void)
{
	if (!gJsDone) return FALSE;
	check("GitHub view: headings, the properties and the table, and [[links]] rendered",
	      gJsText && strstr(gJsText, "\"h1\":\"Heading one\"") && strstr(gJsText, "\"table\":3") && strstr(gJsText, "\"wiki\":1"));
	check("GitHub view: a [[link]] to a file of the open folders is not marked missing", gJsText && strstr(gJsText, "\"missing\":0"));
	check("GitHub view: no script and no event handler of the document runs or stays",
	      gJsText && strstr(gJsText, "\"scripts\":0") && strstr(gJsText, "\"handlers\":false") && strstr(gJsText, "\"pwned\":0"));
	check("GitHub view: the document's picture by its vigia-doc address", gJsText && strstr(gJsText, "vigia-doc://doc/") && strstr(gJsText, "pic.png"));
	/* what the page may not do: reach the network with a script, or read a file outside the reach */
	askPage("try { var s = document.createElement('script'); s.src = 'vigia-doc://doc/etc/hostname'; document.head.appendChild(s); } catch (e) { }"
	    "return await new Promise(function (ok) { var i = new Image(); i.onload = function () { ok('loaded'); }; i.onerror = function () { ok('refused'); };"
	    " i.src = 'vigia-doc://doc/etc/hostname'; });", NULL);
	return TRUE;
}

static gboolean stepReach(void)
{
	if (!gJsDone) return FALSE;
	check("a file outside the document's reach is not served", same(gJsText, "refused"));
	askPage("return eval('1 + 1')", NULL);
	return TRUE;
}

static gboolean stepEval(void)
{
	if (!gJsDone) return FALSE;
	check("the Content Security Policy forbids eval", gJsText == NULL);
	g_action_change_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "mode"), g_variant_new_int32(MODE_VISUAL));
	gCur->dirty = TRUE;
	docSave(gCur, FALSE);
	return TRUE;
}

static gboolean stepSaved(void)
{
	char* raw;
	if (gCur->saving || gWaited < 5) return FALSE;
	raw = get("page/doc.md");
	check("saved byte for byte: front matter, BOM, CRLF and untouched blocks as they were", same(raw, DOC));
	check("saved: no longer marked as modified", !gCur->dirty);
	g_free(raw);
	{
		/* another program saves by writing a new file and renaming it over this one */
		char* tmp = tmpPath("page/.doc.md.tmp");
		char* p = tmpPath("page/doc.md");
		g_file_set_contents(tmp, "# Changed elsewhere\n\nAppended line\n", -1, NULL);
		g_rename(tmp, p);
		g_free(tmp); g_free(p);
	}
	return TRUE;
}

static gboolean stepReloaded(void)
{
	if (gWaited < 20) return FALSE;
	askPage("return mdApp.getMarkdown()", NULL);
	return TRUE;
}

static gboolean stepReloadChecked(void)
{
	if (!gJsDone) return FALSE;
	check("live reload: a file replaced by another program shows at once", gJsText && strstr(gJsText, "Appended line"));
	check("live reload: the document is not marked as modified", !gCur->dirty && !gCur->crlf && !gCur->bom);
	g_object_set_data_full(G_OBJECT(gCur->view), "export-path", tmpPath("page/out.html"), g_free);
	put("page/doc.md", "# Export\n\n![pic](pic.png)\n\n<script>alert(1)</script>\n\n```mermaid\ngraph TD; A-->B;\n```\n");
	return TRUE;
}

static gboolean stepExport(void)
{
	if (gWaited < 20) return FALSE;
	js(gCur, "mdApp.exportHtml('Export')", NULL, NULL, NULL);
	return TRUE;
}

static gboolean stepExported(void)
{
	char* html = get("page/out.html");
	if (!html && gWaited < 80) return FALSE;
	check("export: one page with the picture inside and the diagram drawn",
	      html && strstr(html, "data:image/png;base64,") && strstr(html, "<svg") && strstr(html, "<title>Export</title>"));
	check("export: the document's script is not in the page", html && !strstr(html, "alert(1)"));
	g_free(html);
	askPage("return mdApp.plainText(md)", jsArgs("s", "md", "# Title\n\n**Bold** and `code`.\n"));
	return TRUE;
}

static gboolean stepPlain(void)
{
	if (!gJsDone) return FALSE;
	check("Convert to TXT: the text without its Markdown marks", gJsText && strstr(gJsText, "Bold and code.") && !strstr(gJsText, "**"));
	return TRUE;
}

/* The page's process ends: the document comes back in a new one, and the file is not touched. */
static char* gBefore;

static gboolean stepCrash(void)
{
	gBefore = get("page/doc.md");
	webkit_web_view_terminate_web_process(WEBKIT_WEB_VIEW(gCur->view));
	return TRUE;
}

static gboolean stepCrashAsk(void)
{
	if (gWaited < 20 || !gCur->ready) return FALSE;
	askPage("return mdApp.getMarkdown()", NULL);
	return TRUE;
}

static gboolean stepCrashChecked(void)
{
	char* now;
	if (!gJsDone) return FALSE;
	now = get("page/doc.md");
	check("after its process ends, the page has the document again", gJsText && strstr(gJsText, "# Export"));
	check("and the file is as it was, not marked as modified", same(now, gBefore) && !gCur->dirty);
	g_free(now);
	g_clear_pointer(&gBefore, g_free);
	return TRUE;
}

/* A save over a file another program changed, with no notice of it: the question, and Escape. */
static GtkWindow* questionShown(void)
{
	GListModel* tops = gtk_window_get_toplevels();
	GtkWindow* found = NULL;

	for (guint i = 0; i < g_list_model_get_n_items(tops) && !found; i++)
	{
		GtkWindow* w = g_list_model_get_item(tops, i);
		if (w != gWin && gtk_window_get_transient_for(w) == gWin && gtk_widget_get_visible(GTK_WIDGET(w))) found = w;
		g_object_unref(w);              /* the list keeps it */
	}
	return found;
}

static const char THEIRS[] = "# Written by another program\n";

static gboolean stepSaveOver(void)
{
	if (gCur->monitor) g_file_monitor_cancel(gCur->monitor);
	put("page/doc.md", THEIRS);
	gCur->dirty = TRUE;
	docSave(gCur, FALSE);
	return TRUE;
}

static gboolean stepSaveOverEscape(void)
{
	GtkWindow* q = questionShown();

	if (!q && gWaited < 50) return FALSE;
	check("a save over a file changed on disk asks first", q != NULL);
	/* what Escape does in a dialog: its "close" signal */
	if (q && g_signal_lookup("close", G_OBJECT_TYPE(q))) g_signal_emit_by_name(q, "close");
	else if (q) gtk_window_close(q);
	return TRUE;
}

static gboolean stepSaveOverAsk(void)
{
	if (gWaited < 10) return FALSE;
	askPage("return mdApp.getMarkdown()", NULL);
	return TRUE;
}

static gboolean stepSaveOverChecked(void)
{
	char* now;
	if (!gJsDone) return FALSE;
	now = get("page/doc.md");
	check("Escape there writes nothing over the file", !questionShown() && same(now, THEIRS) && !gCur->saving);
	check("and reloads nothing: the document keeps its text, still marked as modified, and the next save asks again",
	      gJsText && strstr(gJsText, "# Export") && gCur->dirty && !gCur->changePending && g_strcmp0(gCur->diskText, now));
	g_free(now);
	gCur->dirty = FALSE;
	return TRUE;
}

/* Deleting in the Files panel: a file and a folder, each with a tab holding unsaved changes and
 * about to be autosaved (and the file's saved at once, as Ctrl+S would), a tab inside the folder
 * still waiting for its page, and a folder whose name only begins the same, which keeps its tab
 * and its place in the lists. */
static guint gGone, gInside, gWaiting, gKept;

static guint openInNewTab(const char* name)
{
	char* p = tmpPath(name);
	docNew();
	docOpen(p, FALSE);
	g_free(p);
	return gCur->id;
}

static gboolean stepDeleteOpen(void)
{
	put("del/gone.md", "# Gone\n");
	put("del/dir/inside.md", "# Inside\n");
	put("del/dir/sub/waiting.md", "# Waiting\n");
	put("del/dirx/kept.md", "# Kept\n");
	g_clear_pointer(&gJsText, g_free);
	gGone = openInNewTab("del/gone.md");
	gInside = openInNewTab("del/dir/inside.md");
	gKept = openInNewTab("del/dirx/kept.md");
	return TRUE;
}

static gboolean stepDeleteNow(void)
{
	Doc *gone = docById(gGone), *inside = docById(gInside), *kept = docById(gKept), *waiting;
	const char* const favs[] = { "del/gone.md", "del/dir", "del/dirx/kept.md" };
	char *file, *dir;

	if (!gone || !inside || !kept || !gone->diskText || !inside->diskText || !kept->diskText) return FALSE;
	gSet.autoSave = 1;
	gone->dirty = inside->dirty = TRUE;
	docAutosaveAll();
	for (unsigned i = 0; i < G_N_ELEMENTS(favs); i++) g_ptr_array_add(gSet.favorites, tmpPath(favs[i]));
	file = tmpPath("del/dir/sub/waiting.md");
	addRecent(file);
	g_free(file);
	gWaiting = openInNewTab("del/dir/sub/waiting.md");
	waiting = docById(gWaiting);
	check("a tab still waiting for its page, made for the next checks", waiting->pendingPath && !waiting->ready);
	file = tmpPath("del/gone.md");
	dir = tmpPath("del/dir");
	filesDeleteForGood(file);
	filesDeleteForGood(dir);
	/* Ctrl+S on the deleted file's tab, if it were still open */
	if ((gone = docById(gGone))) docSave(gone, FALSE);
	g_free(file);
	g_free(dir);
	return TRUE;
}

static gboolean listHasInside(GPtrArray* list, const char* root)
{
	for (guint i = 0; i < list->len; i++)
		if (pathInside(list->pdata[i], root)) return TRUE;
	return FALSE;
}

static gboolean stepDeleteChecked(void)
{
	char *file, *dir, *kept;
	if (gWaited < 30) return FALSE;     /* past the autosave and the watch of the deleted files */
	file = tmpPath("del/gone.md");
	dir = tmpPath("del/dir");
	kept = tmpPath("del/dirx/kept.md");
	check("delete: the tabs of the file and of the folder close, also one still waiting for its page",
	      !docById(gGone) && !docById(gInside) && !docById(gWaiting));
	check("delete: nothing saves the deleted file back", !g_file_test(file, G_FILE_TEST_EXISTS) && !g_file_test(dir, G_FILE_TEST_EXISTS));
	check("delete: out of Favourites and Open recent, with what was inside the folder",
	      !listHasInside(gSet.favorites, file) && !listHasInside(gSet.favorites, dir)
	      && !listHasInside(gSet.recent, file) && !listHasInside(gSet.recent, dir));
	check("delete: a folder whose name only begins the same keeps its tab and its place in the lists",
	      docById(gKept) && listHas(gSet.favorites, kept) && listHas(gSet.recent, kept));
	g_free(file); g_free(dir); g_free(kept);
	return TRUE;
}

static const Step STEPS[] = { stepReady, stepLoaded, stepText, stepPreview, stepPreviewChecked, stepReach, stepEval,
                              stepSaved, stepReloaded, stepReloadChecked, stepExport, stepExported, stepPlain,
                              stepCrash, stepCrashAsk, stepCrashChecked,
                              stepSaveOver, stepSaveOverEscape, stepSaveOverAsk, stepSaveOverChecked,
                              stepDeleteOpen, stepDeleteNow, stepDeleteChecked };

static gboolean tick(gpointer data)
{
	(void)data;
	gWaited++;
	if (gStep < (int)G_N_ELEMENTS(STEPS) && STEPS[gStep]()) { gStep++; gWaited = 0; }
	else if (gWaited > 300)
	{
		check("the editor page answered in time", FALSE);
		gStep = G_N_ELEMENTS(STEPS);
	}
	if (gStep < (int)G_N_ELEMENTS(STEPS)) return G_SOURCE_CONTINUE;
	g_application_quit(G_APPLICATION(gApp));
	return G_SOURCE_REMOVE;
}

static void onActivate(GApplication* app, gpointer data)
{
	(void)app; (void)data;
	themeInit();
	refreshTheme();
	webInit();
	buildWindow();
	gtk_window_present(gWin);
	g_timeout_add(100, tick, NULL);
}

/* ------------------------------------------------------------------ the run */

int selfTest(const char* logPath)
{
	gLog = !strcmp(logPath, "-") ? stdout : fopen(logPath, "w");
	if (!gLog) { fprintf(stderr, "vigia: cannot write %s\n", logPath); return 1; }
	gTmp = g_dir_make_tmp("vigia-selftest-XXXXXX", NULL);
	setDataRoot(gTmp);
	gNoSave = 1;
	loadSettings();
	gSet.checkUpdates = 0;
	gSet.sampleShown = 1;
	g_ptr_array_set_size(gSet.spellLangs, 0);
	g_ptr_array_add(gSet.spellLangs, g_strdup("en"));
	fprintf(gLog, "Vigia %s self-test\n", VIGIA_VERSION_STR);

	texts();
	addresses();
	reach();
	readWrite();
	deleting();
	profiles();
	wiki();
	embedding();
	versions();
	signatures();
	installing();
	release();
	spellInit();
	spelling();

	gApp = gtk_application_new(APP_ID ".SelfTest", G_APPLICATION_NON_UNIQUE);
	g_signal_connect(gApp, "activate", G_CALLBACK(onActivate), NULL);
	g_application_run(G_APPLICATION(gApp), 0, NULL);
	g_object_unref(gApp);

	fprintf(gLog, "%d checks, %d failed\n", gCount, gFails);
	deleteTree(gTmp, NULL);
	if (gLog != stdout) fclose(gLog);
	return gFails;
}
