/**
  panes.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Two panes beside the text. Contents: the headings of the shown document (the page sends them as
  it changes); a click scrolls to one. Search: every Markdown file of the open folders, searched
  on a worker thread as the words are typed; the results by file and line, and a click opens the
  file at that match.
**/

#include "vigia.h"

#define MAX_RESULTS  500
#define SEARCH_DELAY 350

static GtkWidget *gOutTitle, *gOutList, *gOutEmpty;
static GtkWidget *gSearchTitle, *gSearchEntry, *gSearchStatus, *gSearchList, *gSearchClose;
static guint gSearchTimer;
static int gSearchGen;                  /* the search asked for last; read by the worker thread (g_atomic_int) */

/* ------------------------------------------------------------------ Contents */

static void onHeading(GtkListBox* box, GtkListBoxRow* row, gpointer d)
{
	(void)box; (void)d;
	if (gCur) js(gCur, "mdApp.scrollToHeading(i)", jsArgs("i", "i", gtk_list_box_row_get_index(row)), NULL, NULL);
}

void outlineShow(Doc* d)
{
	GtkWidget* c;
	JsonArray* a = d && d->outline && JSON_NODE_HOLDS_ARRAY(d->outline) ? json_node_get_array(d->outline) : NULL;
	guint n = a ? json_array_get_length(a) : 0;

	while ((c = gtk_widget_get_first_child(gOutList))) gtk_list_box_remove(GTK_LIST_BOX(gOutList), c);
	for (guint i = 0; i < n; i++)
	{
		JsonObject* h = json_array_get_object_element(a, i);
		GtkWidget* l = gtk_label_new(json_object_get_string_member_with_default(h, "text", ""));
		int level = (int)json_object_get_int_member_with_default(h, "level", 1);
		gtk_label_set_xalign(GTK_LABEL(l), 0);
		gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
		gtk_widget_set_margin_start(l, 4 + (level - 1) * 14);
		if (level == 1) gtk_widget_add_css_class(l, "heading");
		gtk_list_box_append(GTK_LIST_BOX(gOutList), l);
	}
	gtk_widget_set_visible(gOutEmpty, n == 0);
}

GtkWidget* paneTitle(void)
{
	GtkWidget* l = gtk_label_new(NULL);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_widget_set_hexpand(l, TRUE);
	gtk_widget_add_css_class(l, "pane-title");
	return l;
}

static GtkWidget* scrolled(GtkWidget* child)
{
	GtkWidget* s = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(s), child);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_widget_set_vexpand(s, TRUE);
	return s;
}

GtkWidget* outlinePane(void)
{
	GtkWidget* pane = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

	gtk_widget_add_css_class(pane, "pane");
	gtk_widget_set_size_request(pane, 160, 100);
	gOutTitle = paneTitle();
	gOutEmpty = gtk_label_new(NULL);
	gtk_label_set_wrap(GTK_LABEL(gOutEmpty), TRUE);
	gtk_label_set_xalign(GTK_LABEL(gOutEmpty), 0);
	gtk_widget_add_css_class(gOutEmpty, "pane-hint");
	gOutList = gtk_list_box_new();
	gtk_widget_add_css_class(gOutList, "navigation-sidebar");
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(gOutList), TRUE);
	g_signal_connect(gOutList, "row-activated", G_CALLBACK(onHeading), NULL);
	gtk_box_append(GTK_BOX(pane), gOutTitle);
	gtk_box_append(GTK_BOX(body), gOutEmpty);
	gtk_box_append(GTK_BOX(body), gOutList);
	gtk_box_append(GTK_BOX(pane), scrolled(body));
	return pane;
}

/* ------------------------------------------------------------------ Search */

typedef struct { char* path; int line; char* text; int index; int total; } Hit;

typedef struct {
	int gen;
	char* query;
	GPtrArray* roots;
	GPtrArray* hits;                    /* of Hit* */
	int files;
	gboolean cut;
} Search;

static void hitFree(gpointer p)
{
	Hit* h = p;
	g_free(h->path);
	g_free(h->text);
	g_free(h);
}

static void searchFree(Search* s)
{
	g_free(s->query);
	g_ptr_array_unref(s->roots);
	g_ptr_array_unref(s->hits);
	g_free(s);
}

static int countIn(const char* hay, const char* needle)
{
	int n = 0;
	size_t len = strlen(needle);
	for (const char* p = strstr(hay, needle); p; p = strstr(p + len, needle)) n++;
	return n;
}

/* The matches of one file, ignoring case; each knows its place among the file's matches. */
static void searchFile(Search* s, const char* path, const char* q)
{
	char* text = readDocument(path, NULL, NULL);
	char** lines;
	int seen = 0, first;

	if (!text) return;
	lines = g_strsplit(text, "\n", -1);
	first = (int)s->hits->len;
	for (int i = 0; lines[i] && s->hits->len < MAX_RESULTS; i++)
	{
		char* folded = g_utf8_casefold(lines[i], -1);
		int n = countIn(folded, q);
		if (n)
		{
			Hit* h = g_new0(Hit, 1);
			h->path = g_strdup(path);
			h->line = i + 1;
			h->text = g_strstrip(g_strdup(lines[i]));
			h->index = seen;
			g_ptr_array_add(s->hits, h);
		}
		seen += n;
		g_free(folded);
	}
	for (guint i = first; i < s->hits->len; i++) ((Hit*)s->hits->pdata[i])->total = seen;
	if ((int)s->hits->len > first) s->files++;
	if (s->hits->len >= MAX_RESULTS) s->cut = TRUE;
	g_strfreev(lines);
	g_free(text);
}

static void searchDir(Search* s, const char* dir, const char* q, int depth)
{
	GDir* d;
	const char* name;

	if (depth > 12 || s->cut || s->gen != g_atomic_int_get(&gSearchGen) || !(d = g_dir_open(dir, 0, NULL))) return;
	while ((name = g_dir_read_name(d)) && !s->cut)
	{
		char* full;
		if (name[0] == '.') continue;
		full = g_build_filename(dir, name, NULL);
		if (g_file_test(full, G_FILE_TEST_IS_DIR)) { if (!g_file_test(full, G_FILE_TEST_IS_SYMLINK)) searchDir(s, full, q, depth + 1); }
		else if (isMarkdown(full)) searchFile(s, full, q);
		g_free(full);
	}
	g_dir_close(d);
}

static void searchWork(GTask* task, gpointer src, gpointer data, GCancellable* c)
{
	Search* s = data;
	char* q = g_utf8_casefold(s->query, -1);
	(void)src; (void)c;
	for (guint i = 0; i < s->roots->len; i++) searchDir(s, s->roots->pdata[i], q, 0);
	g_free(q);
	g_task_return_boolean(task, TRUE);
}

static void clearResults(void)
{
	GtkWidget* c;
	while ((c = gtk_widget_get_first_child(gSearchList))) gtk_list_box_remove(GTK_LIST_BOX(gSearchList), c);
}

typedef struct { char* path; char* query; int index; char* line; int total; int tries; } Jump;

static gboolean jumpWhenReady(gpointer data)
{
	Jump* j = data;
	Doc* d = docByPath(j->path);
	if (d && d->ready && d->path)
	{
		js(d, "mdApp.findAt(q, false, i, line, total)", jsArgs("sisi", "q", j->query, "i", j->index, "line", j->line, "total", j->total), NULL, NULL);
		showFindBar(FALSE, j->query);
	}
	else if (j->tries++ < 25) return G_SOURCE_CONTINUE;
	g_free(j->path); g_free(j->query); g_free(j->line);
	g_free(j);
	return G_SOURCE_REMOVE;
}

static void onResult(GtkListBox* box, GtkListBoxRow* row, gpointer d)
{
	Hit* h = g_object_get_data(G_OBJECT(row), "hit");
	Jump* j;
	(void)box; (void)d;
	if (!h) return;
	docOpen(h->path, TRUE);
	j = g_new0(Jump, 1);
	j->path = g_strdup(h->path);
	j->query = g_strdup(gtk_editable_get_text(GTK_EDITABLE(gSearchEntry)));
	j->index = h->index;
	j->line = g_strdup(h->text);
	j->total = h->total;
	g_timeout_add(200, jumpWhenReady, j);
}

static void searchDone(GObject* src, GAsyncResult* res, gpointer data)
{
	Search* s = data;
	const char* last = NULL;
	char* status;

	(void)src; (void)res;
	if (s->gen != g_atomic_int_get(&gSearchGen)) { searchFree(s); return; }
	clearResults();
	for (guint i = 0; i < s->hits->len; i++)
	{
		Hit* h = s->hits->pdata[i];
		GtkWidget* row;
		char* t;
		GtkWidget* l;
		if (g_strcmp0(last, h->path))
		{
			char* name = g_path_get_basename(h->path);
			GtkWidget* fl = gtk_label_new(name);
			gtk_label_set_xalign(GTK_LABEL(fl), 0);
			gtk_widget_add_css_class(fl, "heading");
			gtk_widget_set_tooltip_text(fl, h->path);
			row = gtk_list_box_row_new();
			gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), fl);
			gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), FALSE);
			gtk_list_box_append(GTK_LIST_BOX(gSearchList), row);
			last = h->path;
			g_free(name);
		}
		t = g_strdup_printf("%d: %s", h->line, h->text);
		l = gtk_label_new(t);
		gtk_label_set_xalign(GTK_LABEL(l), 0);
		gtk_label_set_ellipsize(GTK_LABEL(l), PANGO_ELLIPSIZE_END);
		gtk_widget_set_margin_start(l, 12);
		row = gtk_list_box_row_new();
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), l);
		g_object_set_data(G_OBJECT(row), "hit", h);
		gtk_list_box_append(GTK_LIST_BOX(gSearchList), row);
		g_free(t);
	}
	status = !s->hits->len ? g_strdup(T(S_SEARCH_NONE))
	       : TR(s->cut ? S_SEARCH_COUNT_CUT : S_SEARCH_COUNT, itos(s->hits->len), itos(s->files));
	gtk_label_set_text(GTK_LABEL(gSearchStatus), status);
	g_free(status);
	/* the rows point into the hits: they stay until the next search */
	g_object_set_data_full(G_OBJECT(gSearchList), "search", s, (GDestroyNotify)searchFree);
}

static gboolean searchNow(gpointer data)
{
	const char* q = gtk_editable_get_text(GTK_EDITABLE(gSearchEntry));
	Search* s;
	GTask* t;

	(void)data;
	gSearchTimer = 0;
	g_atomic_int_inc(&gSearchGen);
	if (g_utf8_strlen(q, -1) < 2 || !gSet.folders->len)
	{
		clearResults();
		gtk_label_set_text(GTK_LABEL(gSearchStatus), T(gSet.folders->len ? S_SEARCH_HINT : S_SEARCH_NO_FOLDER));
		return G_SOURCE_REMOVE;
	}
	gtk_label_set_text(GTK_LABEL(gSearchStatus), T(S_SEARCHING));
	s = g_new0(Search, 1);
	s->gen = g_atomic_int_get(&gSearchGen);
	s->query = g_strdup(q);
	s->roots = listNew();
	for (guint i = 0; i < gSet.folders->len; i++) g_ptr_array_add(s->roots, g_strdup(gSet.folders->pdata[i]));
	s->hits = g_ptr_array_new_with_free_func(hitFree);
	t = g_task_new(NULL, NULL, searchDone, s);
	g_task_set_task_data(t, s, NULL);
	g_task_run_in_thread(t, searchWork);
	g_object_unref(t);
	return G_SOURCE_REMOVE;
}

static void onSearchChanged(GtkEditable* e, gpointer d)
{
	(void)e; (void)d;
	if (gSearchTimer) g_source_remove(gSearchTimer);
	gSearchTimer = g_timeout_add(SEARCH_DELAY, searchNow, NULL);
}

static void onSearchClose(GtkButton* b, gpointer d)
{
	(void)b; (void)d;
	gSet.searchPanel = 0;
	saveSettings();
	arrangePanes();
}

void searchFocus(void)
{
	gtk_widget_grab_focus(gSearchEntry);
	searchNow(NULL);
}

GtkWidget* searchPane(void)
{
	GtkWidget* pane = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

	gtk_widget_add_css_class(pane, "pane");
	gtk_widget_set_size_request(pane, 160, 120);
	gSearchTitle = paneTitle();
	gSearchClose = gtk_button_new_from_icon_name("window-close-symbolic");
	gtk_widget_add_css_class(gSearchClose, "flat");
	g_signal_connect(gSearchClose, "clicked", G_CALLBACK(onSearchClose), NULL);
	gtk_box_append(GTK_BOX(head), gSearchTitle);
	gtk_box_append(GTK_BOX(head), gSearchClose);
	gSearchEntry = gtk_search_entry_new();
	gtk_widget_set_margin_start(gSearchEntry, 6);
	gtk_widget_set_margin_end(gSearchEntry, 6);
	g_signal_connect(gSearchEntry, "search-changed", G_CALLBACK(onSearchChanged), NULL);
	gSearchStatus = gtk_label_new(NULL);
	gtk_label_set_wrap(GTK_LABEL(gSearchStatus), TRUE);
	gtk_label_set_xalign(GTK_LABEL(gSearchStatus), 0);
	gtk_widget_add_css_class(gSearchStatus, "pane-hint");
	gSearchList = gtk_list_box_new();
	gtk_widget_add_css_class(gSearchList, "navigation-sidebar");
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(gSearchList), TRUE);
	g_signal_connect(gSearchList, "row-activated", G_CALLBACK(onResult), NULL);
	gtk_box_append(GTK_BOX(pane), head);
	gtk_box_append(GTK_BOX(pane), gSearchEntry);
	gtk_box_append(GTK_BOX(pane), gSearchStatus);
	gtk_box_append(GTK_BOX(pane), scrolled(gSearchList));
	return pane;
}

void panesApplyTexts(void)
{
	char* t = menuText(S_SEARCH_CLOSE_TIP);
	gtk_label_set_text(GTK_LABEL(gOutTitle), T(S_OUTLINE_TITLE));
	gtk_label_set_text(GTK_LABEL(gOutEmpty), T(S_OUTLINE_EMPTY));
	gtk_label_set_text(GTK_LABEL(gSearchTitle), T(S_SEARCH_TITLE));
	gtk_widget_set_tooltip_text(gSearchEntry, T(S_SEARCH_BOX_TIP));
	gtk_widget_set_tooltip_text(gSearchClose, t);
	gtk_accessible_update_property(GTK_ACCESSIBLE(gSearchClose), GTK_ACCESSIBLE_PROPERTY_LABEL, t, -1);
	gtk_label_set_text(GTK_LABEL(gSearchStatus), T(gSet.folders->len ? S_SEARCH_HINT : S_SEARCH_NO_FOLDER));
	g_free(t);
}
