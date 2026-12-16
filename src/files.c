/**
  files.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Files on disk, with no window involved: reading and writing a document (its BOM and line
  endings kept, written through a temporary file so a crash never leaves half of it), the
  addresses the editor page uses for the document's files (vigia-doc://doc/<path>), what a
  document may reach, the [[name]] links and ![[picture]] embeds looked up in the open folders,
  and the pictures written into an exported page.

  A document reaches its own folder, and every folder of the Files panel when it is inside one of
  them; a picture shows from anywhere on this computer. A
  name is looked up without extension, heading, case or accent form; when several files have it,
  the nearest to the document wins (the longest shared path, then the shortest path).
**/

#include "vigia.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <sys/stat.h>
#include <unistd.h>

#define DOC_PREFIX   "vigia-doc://doc"
#define MAX_DEPTH    12
#define MAX_EMBED    25000000           /* a bigger picture keeps its address in an exported page */

static const char* const PICTURE_EXT[] = { ".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".svg", ".avif", ".ico", NULL };
const char* const MARKDOWN_EXT[] = { ".md", ".markdown", ".mdown", ".mkd", NULL };
static const char* const VIEWABLE_EXT[] = { ".png", ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".pdf", NULL };

static gboolean hasExt(const char* path, const char* const* exts)
{
	const char* dot = path ? strrchr(path, '.') : NULL;
	if (!dot || strchr(dot, '/')) return FALSE;
	for (int i = 0; exts[i]; i++)
		if (!g_ascii_strcasecmp(dot, exts[i])) return TRUE;
	return FALSE;
}

gboolean isPicture(const char* path)  { return hasExt(path, PICTURE_EXT); }
gboolean isViewable(const char* path) { return hasExt(path, VIEWABLE_EXT); }

gboolean isMarkdown(const char* path)
{
	static const char* const TXT[] = { ".txt", NULL };
	return hasExt(path, MARKDOWN_EXT) || hasExt(path, TXT);
}

const char* mimeFor(const char* path)
{
	static const char* const MAP[][2] = {
		{ ".png", "image/png" }, { ".jpg", "image/jpeg" }, { ".jpeg", "image/jpeg" }, { ".gif", "image/gif" },
		{ ".webp", "image/webp" }, { ".bmp", "image/bmp" }, { ".svg", "image/svg+xml" }, { ".avif", "image/avif" },
		{ ".ico", "image/x-icon" }, { ".pdf", "application/pdf" }, { ".md", "text/plain" }, { ".txt", "text/plain" },
		{ ".html", "text/html" }, { ".js", "text/javascript" }, { ".css", "text/css" }, { ".woff2", "font/woff2" },
		{ ".woff", "font/woff" }, { ".ttf", "font/ttf" },
	};
	const char* dot = strrchr(path, '.');
	for (unsigned i = 0; dot && i < G_N_ELEMENTS(MAP); i++)
		if (!g_ascii_strcasecmp(dot, MAP[i][0])) return MAP[i][1];
	return "application/octet-stream";
}

/* ------------------------------------------------------------------ addresses */

char* docUrl(const char* path)
{
	char** parts = g_strsplit(path, "/", -1);
	GString* s = g_string_new(DOC_PREFIX);

	for (int i = 0; parts[i]; i++)
	{
		char* e;
		if (!*parts[i]) continue;
		e = g_uri_escape_string(parts[i], NULL, FALSE);
		g_string_append_c(s, '/');
		g_string_append(s, e);
		g_free(e);
	}
	g_strfreev(parts);
	return g_string_free(s, FALSE);
}

char* docBase(const char* docPath)
{
	char *dir, *url, *out;

	if (!docPath) return NULL;
	dir = g_path_get_dirname(docPath);
	url = docUrl(dir);
	out = g_str_has_suffix(url, "/") ? g_strdup(url) : g_strconcat(url, "/", NULL);
	g_free(url);
	g_free(dir);
	return out;
}

/* The path an address stands for, with "." and ".." resolved; NULL for anything else, or for a
 * part that hides a slash or a NUL behind its escapes. */
char* docPathFromUrl(const char* url)
{
	size_t n = strlen(DOC_PREFIX);
	char *rest, **parts, *out = NULL;
	GString* joined;
	gboolean ok = TRUE;

	if (!url || g_ascii_strncasecmp(url, DOC_PREFIX "/", n + 1)) return NULL;
	rest = g_strdup(url + n);
	rest[strcspn(rest, "?#")] = 0;
	parts = g_strsplit(rest, "/", -1);
	joined = g_string_new(NULL);
	for (int i = 0; parts[i] && ok; i++)
	{
		char* u;
		if (!*parts[i]) continue;
		u = g_uri_unescape_string(parts[i], "/");
		if (!u) ok = FALSE;
		else { g_string_append_c(joined, '/'); g_string_append(joined, u); }
		g_free(u);
	}
	if (ok && joined->len) out = g_canonicalize_filename(joined->str, "/");
	g_string_free(joined, TRUE);
	g_strfreev(parts);
	g_free(rest);
	return out;
}

/* ------------------------------------------------------------------ reach */

gboolean pathInside(const char* path, const char* root)
{
	size_t n = strlen(root);
	while (n > 1 && root[n - 1] == '/') n--;
	if (strncmp(path, root, n)) return FALSE;
	return path[n] == 0 || path[n] == '/' || (n == 1 && root[0] == '/');
}

/* Paths compared as they really are on disk, so a link inside the document's folder that points
 * somewhere else does not carry the reach with it. */
static char* real(const char* path)
{
	char* r = realpath(path, NULL);
	char* out = r ? g_strdup(r) : g_canonicalize_filename(path, "/");
	free(r);
	return out;
}

gboolean mayReach(const char* path, const char* docPath, GPtrArray* roots)
{
	char *p, *dir, *rdir;
	gboolean inPanel = FALSE, ok = FALSE;

	if (!path || !docPath) return FALSE;
	p = real(path);
	dir = g_path_get_dirname(docPath);
	rdir = real(dir);
	for (guint i = 0; roots && i < roots->len; i++)
	{
		char* r = real(roots->pdata[i]);
		if (pathInside(rdir, r)) inPanel = TRUE;
		g_free(r);
	}
	ok = pathInside(p, rdir);
	for (guint i = 0; !ok && inPanel && i < roots->len; i++)
	{
		char* r = real(roots->pdata[i]);
		ok = pathInside(p, r);
		g_free(r);
	}
	g_free(rdir);
	g_free(dir);
	g_free(p);
	return ok;
}

/* ------------------------------------------------------------------ [[name]] links */

char* wikiKey(const char* name)
{
	char* n = g_utf8_normalize(name, -1, G_NORMALIZE_NFC);
	char* out;
	size_t len;

	if (!n) return g_strdup("");
	n[strcspn(n, "#|")] = 0;
	g_strstrip(n);
	len = strlen(n);
	for (int i = 0; MARKDOWN_EXT[i]; i++)
	{
		size_t e = strlen(MARKDOWN_EXT[i]);
		if (len > e && !g_ascii_strcasecmp(n + len - e, MARKDOWN_EXT[i])) { n[len - e] = 0; break; }
	}
	out = g_utf8_strdown(n, -1);
	g_free(n);
	return out;
}

/* The panel's folders plus the document's own folder, each searched once. */
static GPtrArray* searched(const char* docDir, GPtrArray* roots)
{
	GPtrArray* out = listNew();
	gboolean covered = FALSE;

	for (guint i = 0; roots && i < roots->len; i++)
		if (!listHas(out, roots->pdata[i])) g_ptr_array_add(out, g_strdup(roots->pdata[i]));
	for (guint i = 0; docDir && i < out->len; i++)
		if (pathInside(docDir, out->pdata[i])) covered = TRUE;
	if (docDir && !covered) g_ptr_array_add(out, g_strdup(docDir));
	return out;
}

static gboolean skipName(const char* name)
{
	return name[0] == '.';
}

/* Each Markdown file under dir, by its key. */
static void walk(const char* dir, int depth, GHashTable* byKey)
{
	GDir* d;
	const char* name;

	if (depth > MAX_DEPTH || !(d = g_dir_open(dir, 0, NULL))) return;
	while ((name = g_dir_read_name(d)))
	{
		char* full;
		if (skipName(name)) continue;
		full = g_build_filename(dir, name, NULL);
		if (g_file_test(full, G_FILE_TEST_IS_DIR))
		{
			if (!g_file_test(full, G_FILE_TEST_IS_SYMLINK)) walk(full, depth + 1, byKey);
		}
		else if (hasExt(name, MARKDOWN_EXT))
		{
			char* stem = g_strndup(name, strrchr(name, '.') - name);
			char* key = wikiKey(stem);
			GPtrArray* list = g_hash_table_lookup(byKey, key);
			if (!list) { list = listNew(); g_hash_table_insert(byKey, g_strdup(key), list); }
			g_ptr_array_add(list, g_strdup(full));
			g_free(key);
			g_free(stem);
		}
		g_free(full);
	}
	g_dir_close(d);
}

/* The files of the searched folders by key, kept for two seconds: a page with a hundred links
 * walks the folders once, and a file another program has just written is found on the next click. */
static GHashTable* gWikiFiles;
static char* gWikiSig;
static gint64 gWikiAt;

static GHashTable* wikiFiles(GPtrArray* roots)
{
	GString* sig = g_string_new(NULL);
	for (guint i = 0; i < roots->len; i++) { g_string_append(sig, roots->pdata[i]); g_string_append_c(sig, '\n'); }
	if (!gWikiFiles || g_strcmp0(sig->str, gWikiSig) || g_get_monotonic_time() - gWikiAt > 2 * G_USEC_PER_SEC)
	{
		if (gWikiFiles) g_hash_table_destroy(gWikiFiles);
		gWikiFiles = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, (GDestroyNotify)g_ptr_array_unref);
		for (guint i = 0; i < roots->len; i++) walk(roots->pdata[i], 0, gWikiFiles);
		g_free(gWikiSig);
		gWikiSig = g_strdup(sig->str);
		gWikiAt = g_get_monotonic_time();
	}
	g_string_free(sig, TRUE);
	return gWikiFiles;
}

void wikiForget(void)
{
	gWikiAt = 0;
}

static int sharedParts(const char* file, const char* dir)
{
	char* fdir = g_path_get_dirname(file);
	char** a = g_strsplit(fdir, "/", -1);
	char** b = g_strsplit(dir, "/", -1);
	int n = 0;

	while (a[n] && b[n] && !strcmp(a[n], b[n])) n++;
	g_strfreev(a); g_strfreev(b);
	g_free(fdir);
	return n;
}

static int depthOf(const char* path)
{
	int n = 0;
	for (const char* p = path; *p; p++) n += *p == '/';
	return n;
}

/* Of several files with the name, the nearest to the document; without one, the first found. */
static char* nearest(GPtrArray* hits, const char* docDir)
{
	const char* best = hits->pdata[0];
	for (guint i = 1; docDir && i < hits->len; i++)
	{
		const char* h = hits->pdata[i];
		int s = sharedParts(h, docDir), bs = sharedParts(best, docDir);
		if (s > bs || (s == bs && depthOf(h) < depthOf(best))) best = h;
	}
	return g_strdup(best);
}

char* wikiResolve(const char* name, const char* docDir, GPtrArray* roots)
{
	GPtrArray* where = searched(docDir, roots);
	char* key = wikiKey(name);
	GPtrArray* hits = g_hash_table_lookup(wikiFiles(where), key);
	char* out = hits && hits->len ? nearest(hits, docDir) : NULL;

	g_free(key);
	g_ptr_array_unref(where);
	return out;
}

static void lookFor(const char* dir, int depth, const char* file, const char* tail, GPtrArray* hits)
{
	GDir* d;
	const char* name;

	if (depth > MAX_DEPTH || hits->len > 50 || !(d = g_dir_open(dir, 0, NULL))) return;
	while ((name = g_dir_read_name(d)))
	{
		char* full;
		if (skipName(name)) continue;
		full = g_build_filename(dir, name, NULL);
		if (g_file_test(full, G_FILE_TEST_IS_DIR))
		{
			if (!g_file_test(full, G_FILE_TEST_IS_SYMLINK)) lookFor(full, depth + 1, file, tail, hits);
		}
		else if (!g_ascii_strcasecmp(name, file) && g_str_has_suffix(full, tail) && !listHas(hits, full))
			g_ptr_array_add(hits, g_strdup(full));
		g_free(full);
	}
	g_dir_close(d);
}

/* The file a ![[name]] picture points to: that file name (or the end of that path) in the folders
 * searched for [[name]], the nearest to the document first. */
char* wikiFindFile(const char* name, const char* docDir, GPtrArray* roots)
{
	char* want = g_strstrip(g_strdup(name));
	char* rel = want;
	char *file, *tail, *out = NULL;
	GPtrArray *where, *hits;

	while (*rel == '/') rel++;
	file = g_path_get_basename(rel);
	if (!*rel || !strcmp(file, ".") || !strcmp(file, "/")) { g_free(file); g_free(want); return NULL; }
	tail = g_strconcat("/", rel, NULL);
	where = searched(docDir, roots);
	hits = listNew();
	for (guint i = 0; i < where->len; i++) lookFor(where->pdata[i], 0, file, tail, hits);
	if (hits->len) out = nearest(hits, docDir);
	g_ptr_array_unref(hits);
	g_ptr_array_unref(where);
	g_free(tail);
	g_free(file);
	g_free(want);
	return out;
}

/* ------------------------------------------------------------------ reading and writing */

static int countOf(const char* text, const char* what)
{
	int n = 0;
	for (const char* p = strstr(text, what); p; p = strstr(p + strlen(what), what)) n++;
	return n;
}

/* The text of a file: UTF-8, or UTF-16 when a BOM says so. A byte that is not UTF-8 reads as
 * U+FFFD, and the text is then not the file's (form->utf8 is FALSE): it is never written over it. */
char* readDocument(const char* path, TextForm* form, GError** error)
{
	char* data = NULL;
	gsize len = 0;
	char* text = NULL;
	const guint8* u;
	gboolean bom, utf8 = FALSE;

	if (!g_file_get_contents(path, &data, &len, error)) return NULL;
	u = (const guint8*)data;
	bom = len >= 3 && u[0] == 0xEF && u[1] == 0xBB && u[2] == 0xBF;
	if (len >= 2 && u[0] == 0xFF && u[1] == 0xFE) text = g_convert(data + 2, (gssize)len - 2, "UTF-8", "UTF-16LE", NULL, NULL, NULL);
	else if (len >= 2 && u[0] == 0xFE && u[1] == 0xFF) text = g_convert(data + 2, (gssize)len - 2, "UTF-8", "UTF-16BE", NULL, NULL, NULL);
	if (!text)
	{
		const char* body = data + (bom ? 3 : 0);
		gsize n = len - (bom ? 3 : 0);
		utf8 = g_utf8_validate(body, (gssize)n, NULL);
		text = g_utf8_make_valid(body, (gssize)n);
	}
	if (form)
	{
		form->bom = bom;
		form->crlf = countOf(text, "\r\n") * 2 > countOf(text, "\n");
		form->utf8 = utf8;
	}
	g_free(data);
	return text;
}

/* A line of the page against one of the file, which may keep the \r of its line ending. */
static gboolean sameLine(const char* now, const char* was)
{
	size_t n = strlen(was);
	if (n && was[n - 1] == '\r') n--;
	return strlen(now) == n && !memcmp(now, was, n);
}

/* The text with the line endings of the file. All of one kind (crlf says which) when the file's
 * are; when the file (disk, its text before this save) mixes them, the lines before and after what
 * changed keep the ending they had. */
char* withEndings(const char* text, const char* disk, gboolean crlf)
{
	GString* out = g_string_sized_new(strlen(text) + 64);
	int dos = disk ? countOf(disk, "\r\n") : 0;

	if (!dos || dos == countOf(disk, "\n"))
	{
		for (const char* p = text; *p; p++)
		{
			if (*p == '\r' && p[1] == '\n') continue;
			if (*p == '\n' && crlf) g_string_append_c(out, '\r');
			g_string_append_c(out, *p);
		}
	}
	else
	{
		char* lf = withEndings(text, NULL, FALSE);
		char **now = g_strsplit(lf, "\n", -1), **was = g_strsplit(disk, "\n", -1);
		int n = (int)g_strv_length(now), w = (int)g_strv_length(was), head = 0, tail = 0;

		while (head < n && head < w && sameLine(now[head], was[head])) head++;
		while (tail < MIN(n, w) - head && sameLine(now[n - 1 - tail], was[w - 1 - tail])) tail++;
		for (int i = 0; i < n; i++)
		{
			int from = i < head ? i : i >= n - tail ? w - n + i : -1;
			g_string_append(out, now[i]);
			if (i == n - 1) break;          /* the last line has no ending */
			if (from >= 0 && from < w - 1 ? g_str_has_suffix(was[from], "\r") : crlf) g_string_append_c(out, '\r');
			g_string_append_c(out, '\n');
		}
		g_strfreev(now);
		g_strfreev(was);
		g_free(lf);
	}
	return g_string_free(out, FALSE);
}

/* The text with the file's line endings and BOM. A file that is a link is written where it
 * points, so the link stays; the permissions of the old file are kept. A read-only file is
 * refused: replacing it would only need permission on its folder. */
gboolean writeDocument(const char* path, const char* text, const char* disk, gboolean bom, gboolean crlf, GError** error)
{
	char *body, *target = realpath(path, NULL);
	const char* where = target ? target : path;
	GString* out;
	GError* e = NULL;
	struct stat st;
	int mode = 0666;
	gboolean ok;

	if (target && g_access(where, W_OK) != 0)
	{
		int err = errno;
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(err), "%s: %s", where, g_strerror(err));
		free(target);
		return FALSE;
	}
	body = withEndings(text, disk, crlf);
	out = g_string_new(bom ? "\xEF\xBB\xBF" : "");
	g_string_append(out, body);
	g_free(body);
	if (g_stat(where, &st) == 0) mode = st.st_mode & 07777;
	else { mode_t m = umask(0); umask(m); mode &= ~m; }
	ok = g_file_set_contents_full(where, out->str, (gssize)out->len, G_FILE_SET_CONTENTS_CONSISTENT, mode, &e);
	/* a folder that takes no new files, so no temporary one, may hold a file that can be written */
	if (!ok && target && (g_error_matches(e, G_FILE_ERROR, G_FILE_ERROR_ACCES) || g_error_matches(e, G_FILE_ERROR, G_FILE_ERROR_PERM)))
	{
		g_clear_error(&e);
		ok = g_file_set_contents_full(where, out->str, (gssize)out->len, G_FILE_SET_CONTENTS_NONE, mode, &e);
	}
	if (e) g_propagate_error(error, e);
	free(target);
	g_string_free(out, TRUE);
	return ok;
}

gboolean deleteTree(const char* path, GError** error)
{
	GFile* f = g_file_new_for_path(path);
	gboolean ok;

	/* only a real folder is gone through: opening a link to one would empty the folder it points to */
	if (g_file_query_file_type(f, G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, NULL) == G_FILE_TYPE_DIRECTORY)
	{
		GDir* d = g_dir_open(path, 0, NULL);
		const char* name;
		while (d && (name = g_dir_read_name(d)))
		{
			char* c = g_build_filename(path, name, NULL);
			deleteTree(c, NULL);
			g_free(c);
		}
		if (d) g_dir_close(d);
	}
	ok = g_file_delete(f, NULL, error);
	g_object_unref(f);
	return ok;
}

char* stemOf(const char* path)
{
	char* name = g_path_get_basename(path);
	char* dot = strrchr(name, '.');
	if (dot && dot != name) *dot = 0;
	return name;
}

/* "base.ext", or "base (2).ext", "base (3).ext"... the first name not taken in dir. */
char* uniqueName(const char* dir, const char* base, const char* ext)
{
	for (int n = 1; ; n++)
	{
		char* name = n == 1 ? g_strconcat(base, ext, NULL) : g_strdup_printf("%s (%d)%s", base, n, ext);
		char* full = g_build_filename(dir, name, NULL);
		g_free(name);
		if (!g_file_test(full, G_FILE_TEST_EXISTS)) return full;
		g_free(full);
	}
}

/* ------------------------------------------------------------------ an exported page */

typedef struct { const char* docPath; GPtrArray* roots; } EmbedCtx;

static char* attr(const char* tag, const char* name)
{
	char* pat = g_strdup_printf("\\s%s=\"([^\"]*)\"", name);
	GRegex* re = g_regex_new(pat, 0, 0, NULL);
	GMatchInfo* mi = NULL;
	char* v = NULL;

	if (g_regex_match(re, tag, 0, &mi))
	{
		char* raw = g_match_info_fetch(mi, 1);
		GString* s = g_string_new(raw);
		g_string_replace(s, "&quot;", "\"", 0);
		g_string_replace(s, "&lt;", "<", 0);
		g_string_replace(s, "&gt;", ">", 0);
		g_string_replace(s, "&amp;", "&", 0);
		v = g_string_free(s, FALSE);
		g_free(raw);
	}
	g_match_info_free(mi);
	g_regex_unref(re);
	g_free(pat);
	return v;
}

static gboolean embedOne(const GMatchInfo* mi, GString* res, gpointer data)
{
	EmbedCtx* c = data;
	char* tag = g_match_info_fetch(mi, 0);
	char* src = attr(tag, "src");
	char* file = src ? docPathFromUrl(src) : NULL;
	char* bytes = NULL;
	gsize len = 0;
	struct stat st;

	if (!file || !g_file_test(file, G_FILE_TEST_IS_REGULAR))
	{
		char* embed = attr(tag, "data-embed");
		g_free(file);
		file = NULL;
		if (embed)
		{
			char* dir = c->docPath ? g_path_get_dirname(c->docPath) : NULL;
			file = wikiFindFile(embed, dir, c->roots);
			g_free(dir);
		}
		g_free(embed);
	}
	if (file && isPicture(file) && g_stat(file, &st) == 0 && st.st_size <= MAX_EMBED && g_file_get_contents(file, &bytes, &len, NULL))
	{
		char* b64 = g_base64_encode((guint8*)bytes, len);
		const char* at = strstr(tag, " src=\"");
		if (at)
		{
			const char* end = strchr(at + 6, '"');
			g_string_append_len(res, tag, at + 6 - tag);
			g_string_append_printf(res, "data:%s;base64,%s", mimeFor(file), b64);
			g_string_append(res, end);
		}
		else g_string_append(res, tag);
		g_free(b64);
	}
	else g_string_append(res, tag);   /* missing, too big or unreadable: the address stays */
	g_free(bytes);
	g_free(file);
	g_free(src);
	g_free(tag);
	return FALSE;
}

char* embedPictures(const char* body, const char* docPath, GPtrArray* roots)
{
	GRegex* re = g_regex_new("<img\\b[^>]*>", G_REGEX_CASELESS, 0, NULL);
	EmbedCtx c = { docPath, roots };
	char* out = g_regex_replace_eval(re, body, -1, 0, 0, embedOne, &c, NULL);
	g_regex_unref(re);
	return out ? out : g_strdup(body);
}
