/**
  export.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Export to HTML: one self-contained page, as the GitHub view shows the document (Mermaid
  diagrams drawn, code highlighted), with GitHub's stylesheet inside it, KaTeX's with its fonts when
  there are formulas, and the document's local pictures written into it, so it shows the same
  anywhere, without a network connection too. Convert to TXT: the file as it reads in
  the GitHub view, without the Markdown marks, next to it as name.txt.
**/

#include "vigia.h"

static char* readWeb(const char* name, GError** error)
{
	char* path = g_build_filename(gWebDir, "lib", name, NULL);
	char* text = NULL;
	g_file_get_contents(path, &text, NULL, error);
	g_free(path);
	return text;
}

static gboolean fontInline(const GMatchInfo* m, GString* out, gpointer data)
{
	char* name = g_match_info_fetch(m, 1);
	char* path = g_build_filename(gWebDir, "lib", "fonts", name, NULL);
	char* bytes = NULL;
	gsize n = 0;

	(void)data;
	if (g_file_get_contents(path, &bytes, &n, NULL))
	{
		char* b64 = g_base64_encode((const guchar*)bytes, n);
		g_string_append_printf(out, "url(data:font/woff2;base64,%s) format(\"woff2\")", b64);
		g_free(b64);
	}
	else
	{
		/* a font that is missing keeps its address: the formulas still show, in another font */
		char* whole = g_match_info_fetch(m, 0);
		g_string_append(out, whole);
		g_free(whole);
	}
	g_free(bytes);
	g_free(path);
	g_free(name);
	return FALSE;
}

/* KaTeX's stylesheet with its fonts written into it as data: addresses (only the WOFF2 file of
 * each, which every current browser reads), so formulas need no network either. */
char* katexInline(GError** error)
{
	char* css = readWeb("katex.min.css", error);
	GRegex* re;
	char* out;

	if (!css) return NULL;
	re = g_regex_new("url\\(fonts/([\\w-]+\\.woff2)\\) format\\(\"woff2\"\\)(,url\\(fonts/[^)]+\\) format\\(\"[^\"]+\"\\))*",
	                 0, 0, NULL);
	out = g_regex_replace_eval(re, css, -1, 0, 0, fontInline, NULL, error);
	g_regex_unref(re);
	g_free(css);
	return out;
}

static char* escapeHtml(const char* s)
{
	return g_markup_escape_text(s, -1);
}

void exportWrite(Doc* d, JsonObject* m)
{
	const char* file = g_object_get_data(G_OBJECT(d->view), "export-path");
	gboolean dark = !g_strcmp0(json_object_get_string_member_with_default(m, "theme", ""), "dark");
	gboolean math = json_object_get_boolean_member_with_default(m, "math", FALSE);
	GError* e = NULL;
	char *css, *hl = NULL, *katex = NULL, *body, *title, *html;

	if (!file) return;
	css = readWeb(dark ? "github-markdown-dark.css" : "github-markdown-light.css", &e);
	if (css) hl = readWeb(dark ? "hljs-dark.css" : "hljs-light.css", &e);
	if (hl) katex = math ? katexInline(&e) : g_strdup("");
	if (!css || !hl || !katex)
	{
		/* a damaged installation is said, not only noted */
		char* msg = TR(S_ERR_SAVE, e->message);
		showMessage(msg);
		g_free(msg);
		g_error_free(e);
		g_free(css);
		g_free(hl);
		g_object_set_data(G_OBJECT(d->view), "export-path", NULL);
		return;
	}
	body = embedPictures(json_object_get_string_member_with_default(m, "body", ""), d->path, gSet.folders);
	title = escapeHtml(json_object_get_string_member_with_default(m, "title", ""));
	html = g_strdup_printf(
		"<!doctype html>\n<html lang=\"%s\">\n<head>\n<meta charset=\"utf-8\">\n"
		"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
		"<meta name=\"generator\" content=\"Vigía %s\">\n<title>%s</title>\n"
		"<style>\n%s\n%s\n%s\nbody { margin: 0; background: %s; }\n"
		".markdown-body { box-sizing: border-box; max-width: 980px; margin: 0 auto; padding: 45px; }\n"
		"@media (max-width: 767px) { .markdown-body { padding: 15px; } }\n</style>\n</head>\n<body>\n"
		"<article class=\"markdown-body\">\n%s\n</article>\n</body>\n</html>\n",
		langCode(gLang), VIGIA_VERSION_STR, title,
		katex, css, hl, dark ? "#0d1117" : "#ffffff", body);
	if (!g_file_set_contents(file, html, -1, &e))
	{
		char* msg = TR(S_ERR_SAVE, e->message);
		showMessage(msg);
		g_free(msg);
		g_error_free(e);
	}
	g_object_set_data(G_OBJECT(d->view), "export-path", NULL);
	g_free(html); g_free(title); g_free(body); g_free(katex); g_free(hl); g_free(css);
}

static void exportChosen(GObject* src, GAsyncResult* res, gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));
	GFile* f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
	char* path = f ? g_file_get_path(f) : NULL;

	if (path && d)
	{
		char* stem = stemOf(docTitle(d));
		g_object_set_data_full(G_OBJECT(d->view), "export-path", g_strdup(path), g_free);
		js(d, "mdApp.exportHtml(title)", jsArgs("s", "title", stem), NULL, NULL);
		g_free(stem);
	}
	g_free(path);
	if (f) g_object_unref(f);
}

void exportHtml(Doc* d)
{
	static const char* const HTML[] = { ".html", NULL };
	GtkFileDialog* fd = gtk_file_dialog_new();
	char* name = stemOf(docTitle(d));
	char* file = g_strconcat(name, ".html", NULL);

	dialogFilter(fd, T(S_HTML_FILTER), HTML);
	gtk_file_dialog_set_initial_name(fd, file);
	if (d->path)
	{
		char* dir = g_path_get_dirname(d->path);
		GFile* f = g_file_new_for_path(dir);
		gtk_file_dialog_set_initial_folder(fd, f);
		g_object_unref(f);
		g_free(dir);
	}
	gtk_file_dialog_save(fd, gWin, NULL, exportChosen, GUINT_TO_POINTER(d->id));
	g_object_unref(fd);
	g_free(file);
	g_free(name);
}

/* ------------------------------------------------------------------ Convert to TXT */

typedef struct { char* path; } Txt;

static void txtReady(JSCValue* v, gpointer data)
{
	Txt* t = data;
	char* name = stemOf(t->path);
	char* dir = g_path_get_dirname(t->path);
	GError* e = NULL;
	char* msg;

	if (v && jsc_value_is_string(v))
	{
		char* text = jsc_value_to_string(v);
		char* target = uniqueName(dir, name, ".txt");   /* an existing .txt is never overwritten */
		char* shown = g_path_get_basename(target);
		if (g_file_set_contents(target, text, -1, &e)) msg = TR(S_TXT_DONE, shown);
		else { msg = TR(S_TXT_FAILED, e->message); g_error_free(e); }
		g_free(shown); g_free(target); g_free(text);
	}
	else msg = TR(S_TXT_FAILED, name);
	flash(msg);
	g_free(msg); g_free(dir); g_free(name);
	g_free(t->path);
	g_free(t);
}

void convertToTxt(const char* path)
{
	char* text = readDocument(path, NULL, NULL);
	Txt* t;

	if (!text) { flash(T(S_ITEM_GONE)); filesRefresh(); return; }
	if (!gCur || !gCur->ready) { g_free(text); return; }
	t = g_new0(Txt, 1);
	t->path = g_strdup(path);
	js(gCur, "return mdApp.plainText(md)", jsArgs("s", "md", text), txtReady, t);
	g_free(text);
}
