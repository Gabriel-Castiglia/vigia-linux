/**
  doc.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The documents, one per tab, each with its own editor page (so its own undo history and scroll
  position): opening, saving, closing, the messages of the page, and three things that keep the
  work safe.
  - Live reload: the file is watched (GFileMonitor, which also follows a program that saves by
    writing a new file and renaming it over the old one). A change made by another program is
    shown at once, in place, keeping the reader where they were; with unsaved changes Vigia asks
    first. A burst of writes always ends with the last version on screen.
  - Autosave: a document with a name is written 1.5 s after the typing stops, never over a change
    made by another program, never an untitled document or the sample.
  - Recovery: every 20 s, and when Vigia is told to end (SIGTERM), each document with unsaved
    changes leaves a draft in ~/.local/state/vigia/recovery; a Vigia that closed without saving
    offers them at the next start, and a page whose process dies comes back from its own.
**/

#include "vigia.h"

#include <glib-unix.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <unistd.h>

#define AUTOSAVE_MS   1500
#define DRAFT_SECONDS 20
#define MAX_CLOSED    20

GPtrArray* gDocs;
Doc* gCur;

static GPtrArray* gClosed;              /* paths of closed tabs, the last one at the end */
static guint gNextId = 1;
static gboolean gRecoveryOffered;

static gboolean loadFile(Doc* d, const char* path);
static char* draftFile(const char* id, const char* ext);
static void saveWith(Doc* d, gboolean dialog, Then then, gpointer data);
static void watch(Doc* d);
static void scheduleAutosave(Doc* d);
static void clearDraft(Doc* d);
static void noticeChange(Doc* d);
static void docOfferRecovery(void);

Doc* docById(guint id)
{
	for (guint i = 0; gDocs && i < gDocs->len; i++)
		if (((Doc*)gDocs->pdata[i])->id == id) return gDocs->pdata[i];
	return NULL;
}

/* The tab of a file, also while the file waits for its page. */
Doc* docByPath(const char* path)
{
	for (guint i = 0; gDocs && i < gDocs->len; i++)
	{
		Doc* d = gDocs->pdata[i];
		if (!g_strcmp0(d->path ? d->path : d->pendingPath, path)) return d;
	}
	return NULL;
}

const char* docTitle(Doc* d)
{
	static char* name;
	if (d->sample) return T(S_SAMPLE_TITLE);
	if (!d->path) return T(S_UNTITLED);
	g_free(name);
	name = g_path_get_basename(d->path);
	return name;
}

/* ------------------------------------------------------------------ tabs */

static void onCloseClicked(GtkButton* b, gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));
	(void)b;
	if (d) docClose(d, NULL, NULL);
}

static void onTabClick(GtkGestureClick* g, int n, double x, double y, gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));
	(void)n; (void)x; (void)y;
	if (!d) return;
	if (gtk_gesture_single_get_current_button(GTK_GESTURE_SINGLE(g)) == GDK_BUTTON_MIDDLE) docClose(d, NULL, NULL);
	else if (n == 2 && d->passing) docSetPassing(d, FALSE);   /* a double click keeps a passing tab, as in VS Code */
}

/* The right-click of a tab remembers which one it was for the tab menu (window.c). */
static void onTabMenu(GtkGestureClick* g, int n, double x, double y, gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));
	GtkWidget* tab = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
	GMenu* m;

	(void)n;
	if (!d) return;
	docShow(d);
	m = g_menu_new();
	g_menu_append(m, T(S_TAB_CLOSE), "win.close-tab");
	g_menu_append(m, T(S_TAB_CLOSE_OTHERS), "win.close-others");
	g_menu_append(m, T(S_TAB_CLOSE_RIGHT), "win.close-right");
	g_menu_append(m, T(S_TAB_CLOSE_ALL), "win.close-all");
	g_menu_append(m, T(S_TAB_REOPEN), "win.reopen-tab");
	popupMenu(tab, m, x, y);
	g_object_unref(m);
}

static GtkWidget* tabWidget(Doc* d)
{
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
	GtkWidget* close = gtk_button_new_from_icon_name("window-close-symbolic");
	GtkGesture* click = gtk_gesture_click_new();
	GtkGesture* menu = gtk_gesture_click_new();
	char* tip = menuText(S_TAB_CLOSE);

	d->name = gtk_label_new(NULL);
	gtk_label_set_ellipsize(GTK_LABEL(d->name), PANGO_ELLIPSIZE_MIDDLE);
	gtk_label_set_max_width_chars(GTK_LABEL(d->name), 28);
	gtk_widget_add_css_class(close, "flat");
	gtk_widget_set_tooltip_text(close, tip);
	gtk_accessible_update_property(GTK_ACCESSIBLE(close), GTK_ACCESSIBLE_PROPERTY_LABEL, tip, -1);
	g_free(tip);
	g_signal_connect(close, "clicked", G_CALLBACK(onCloseClicked), GUINT_TO_POINTER(d->id));
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(click), 0);
	g_signal_connect(click, "pressed", G_CALLBACK(onTabClick), GUINT_TO_POINTER(d->id));
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(menu), GDK_BUTTON_SECONDARY);
	g_signal_connect(menu, "pressed", G_CALLBACK(onTabMenu), GUINT_TO_POINTER(d->id));
	gtk_widget_add_controller(box, GTK_EVENT_CONTROLLER(click));
	gtk_widget_add_controller(box, GTK_EVENT_CONTROLLER(menu));
	gtk_box_append(GTK_BOX(box), d->name);
	gtk_box_append(GTK_BOX(box), close);
	return box;
}

/* The pointer of the last right click in a page: where the spelling menu points. */
static void onPagePress(GtkGestureClick* g, int n, double x, double y, gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));
	(void)g; (void)n;
	if (d) { g_object_set_data(G_OBJECT(d->view), "px", GINT_TO_POINTER((int)x)); g_object_set_data(G_OBJECT(d->view), "py", GINT_TO_POINTER((int)y)); }
}

Doc* docNew(void)
{
	Doc* d = g_new0(Doc, 1);
	GtkGesture* g = gtk_gesture_click_new();
	int at;

	if (!gDocs) gDocs = g_ptr_array_new();
	d->id = gNextId++;
	d->recoveryId = g_strdup_printf("%08x%08x", g_random_int(), g_random_int());
	d->view = webNew(d);
	d->tab = tabWidget(d);
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), GDK_BUTTON_SECONDARY);
	gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(g), GTK_PHASE_CAPTURE);
	g_signal_connect(g, "pressed", G_CALLBACK(onPagePress), GUINT_TO_POINTER(d->id));
	gtk_widget_add_controller(d->view, GTK_EVENT_CONTROLLER(g));

	at = gCur ? gtk_notebook_page_num(GTK_NOTEBOOK(gNotebook), gCur->view) + 1 : -1;
	g_ptr_array_add(gDocs, d);
	gtk_notebook_insert_page(GTK_NOTEBOOK(gNotebook), d->view, d->tab, at);
	gtk_notebook_set_tab_reorderable(GTK_NOTEBOOK(gNotebook), d->view, TRUE);
	refreshTab(d);
	gtk_notebook_set_current_page(GTK_NOTEBOOK(gNotebook), gtk_notebook_page_num(GTK_NOTEBOOK(gNotebook), d->view));
	return d;
}

void docShow(Doc* d)
{
	int n = gtk_notebook_page_num(GTK_NOTEBOOK(gNotebook), d->view);
	if (gtk_notebook_get_current_page(GTK_NOTEBOOK(gNotebook)) != n) { gtk_notebook_set_current_page(GTK_NOTEBOOK(gNotebook), n); return; }
	gCur = d;
	refreshDocUi();
	outlineShow(d);
	filesCurrentChanged();
	if (d->ready) gtk_widget_grab_focus(d->view);
	/* a change on disk while the tab was hidden is looked at now */
	if (d->changedOnDisk && d->path) { d->changedOnDisk = FALSE; noticeChange(d); }
}

void docSetPassing(Doc* d, gboolean on)
{
	d->passing = on;
	refreshTab(d);
}

/* The tab for a file: its own if it is open, else the passing tab (a click in the Files panel), an
 * untouched empty tab, or a new one. */
void docOpen(const char* path, gboolean passing)
{
	char* full = g_canonicalize_filename(path, NULL);
	Doc* d = docByPath(full);

	passing = passing && gSet.previewTab;
	if (d)
	{
		if (!passing && d->passing) docSetPassing(d, FALSE);
		docShow(d);
		g_free(full);
		return;
	}
	for (guint i = 0; passing && !d && i < gDocs->len; i++)
	{
		Doc* x = gDocs->pdata[i];
		if (x->passing && !x->dirty) d = x;
	}
	if (!d && gCur && !gCur->path && !gCur->pendingPath && !gCur->dirty && (!gCur->sample || !gCur->ready)) d = gCur;
	if (!d) d = docNew();
	d->passing = passing;
	docShow(d);
	if (d->ready) loadFile(d, full);
	else { g_free(d->pendingPath); d->pendingPath = g_strdup(full); }
	refreshTab(d);
	g_free(full);
}

/* ------------------------------------------------------------------ loading */

static void gotWords(JSCValue* v, gpointer data)
{
	Doc* d = data;
	if (v && jsc_value_is_number(v)) d->words = jsc_value_to_int32(v);
	if (d == gCur) refreshDocUi();
}

static void askWords(Doc* d)
{
	js(d, "return mdApp.words()", NULL, gotWords, d);
}

/* The text in the page as it came from disk; base is the document's folder, for its pictures. */
static void pageLoad(Doc* d, const char* text, const char* path)
{
	char* base = docBase(path);
	js(d, "return mdApp.load(text, base || null)", jsArgs("ss", "text", text, "base", base), NULL, NULL);
	g_free(base);
	askWords(d);
}

static gboolean docLocked(Doc* d)
{
	return gSet.readOnly || d->notUtf8;
}

static void lockPage(Doc* d)
{
	js(d, "mdApp.setLocked(!!on)", jsArgs("b", "on", docLocked(d)), NULL, NULL);
}

void docsLock(void)
{
	for (guint i = 0; i < gDocs->len; i++)
		if (((Doc*)gDocs->pdata[i])->ready) lockPage(gDocs->pdata[i]);
}

/* What is remembered of the text read from the file, for the next save and to tell a change made
 * by another program; the text now belongs to the document. */
static void noteRead(Doc* d, char* text, const TextForm* form)
{
	gboolean was = d->notUtf8;
	g_free(d->diskText);
	d->diskText = text;
	d->bom = form->bom;
	d->crlf = form->crlf;
	d->notUtf8 = !form->utf8;
	if (was != d->notUtf8 && d->ready) lockPage(d);
}

/* The document no longer holds a file: untitled again. */
static void forgetFile(Doc* d)
{
	const TextForm none = { FALSE, FALSE, TRUE };
	g_clear_pointer(&d->path, g_free);
	noteRead(d, NULL, &none);
	watch(d);
}

/* FALSE, with a message, when the file cannot be read. */
static gboolean loadFile(Doc* d, const char* path)
{
	GError* e = NULL;
	TextForm form;
	char* text;

	if (!g_file_test(path, G_FILE_TEST_IS_REGULAR))
	{
		char* m = TR(S_NOT_FOUND, path);
		showMessage(m);
		g_free(m);
		if (listRemove(gSet.recent, path)) { saveSettings(); rebuildMenu(); }
		return FALSE;
	}
	if (!(text = readDocument(path, &form, &e)))
	{
		char* m = TR(S_ERR_OPEN, e->message);
		showMessage(m);
		g_free(m);
		g_error_free(e);
		return FALSE;
	}
	pageLoad(d, text, path);
	if (g_strcmp0(d->path, path)) { g_free(d->path); d->path = g_strdup(path); }
	noteRead(d, text, &form);
	d->dirty = d->sample = FALSE;
	watch(d);
	addRecent(path);
	rebuildMenu();
	refreshTab(d);
	if (d == gCur) { refreshDocUi(); filesCurrentChanged(); }
	if (d->notUtf8) flash(T(S_NOT_UTF8));
	return TRUE;
}

void docLoadSample(void)
{
	char* name = g_strdup_printf("samples/sample%s%s.md", gLang == LANG_EN ? "" : ".", gLang == LANG_EN ? "" : langCode(gLang));
	char* file = findShared(name);
	char* text = readDocument(file, NULL, NULL);
	Doc* d = gCur && !gCur->path && !gCur->dirty ? gCur : docNew();

	if (text)
	{
		forgetFile(d);
		d->sample = TRUE;
		d->dirty = FALSE;
		if (d->ready) pageLoad(d, text, NULL);
		else { g_free(d->pendingText); d->pendingText = g_strdup(text); }
		refreshTab(d);
		if (d == gCur) refreshDocUi();
	}
	g_free(text);
	g_free(file);
	g_free(name);
}

/* ------------------------------------------------------------------ the page's messages */

static const char* str(JsonObject* m, const char* k)
{
	JsonNode* n = json_object_get_member(m, k);
	return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) == G_TYPE_STRING ? json_node_get_string(n) : "";
}

static gint64 num(JsonObject* m, const char* k)
{
	JsonNode* n = json_object_get_member(m, k);
	return n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n) != G_TYPE_STRING ? json_node_get_int(n) : 0;
}

/* The page's process died with the document in it. What the new page loads is set aside: the draft
 * when there were unsaved changes, the file otherwise. Until then the page is not ready, so nothing
 * is saved from it and the draft is not written over. */
void docPageLost(Doc* d)
{
	char* md;

	if (d->autosave) { g_source_remove(d->autosave); d->autosave = 0; }
	if (!d->ready) return;              /* it had nothing yet: its document still waits */
	d->ready = FALSE;
	md = draftFile(d->recoveryId, ".md");
	if (d->dirty && g_file_get_contents(md, &d->pendingText, NULL, NULL)) flash(T(S_PAGE_RESTARTED_DRAFT));
	else
	{
		flash(T(d->dirty ? S_PAGE_RESTARTED_DRAFT : S_PAGE_RESTARTED));
		d->dirty = d->sample = FALSE;
		if (d->path) { g_free(d->pendingPath); d->pendingPath = g_strdup(d->path); }
	}
	g_free(md);
	refreshTab(d);
}

static void onReady(Doc* d)
{
	js(d, "mdApp.init(lang, theme, mode, !!spell, !!locked, true); mdApp.setWidth(width);",
	   jsArgs("sssbbi", "lang", langCode(gLang), "theme", gDark ? "dark" : "light",
	          "mode", gSet.mode == MODE_SOURCE ? "source" : gSet.mode == MODE_PREVIEW ? "preview" : "visual",
	          "spell", gSet.spell, "locked", docLocked(d), "width", gSet.textWidth), NULL, NULL);
	d->ready = TRUE;
	d->lastEditSeq = 0;                 /* a new page counts its edits from zero */
	if (d->pendingText)
	{
		/* a recovered draft or the sample */
		pageLoad(d, d->pendingText, d->path);
		g_clear_pointer(&d->pendingText, g_free);
		if (d->path) { d->dirty = TRUE; refreshTab(d); }
	}
	else if (d->pendingPath)
	{
		char* p = d->pendingPath;
		d->pendingPath = NULL;
		if (!loadFile(d, p) && d->path) { forgetFile(d); refreshTab(d); }   /* an empty page never stands for a file */
		g_free(p);
	}
	else if (!gSet.sampleShown && !d->path && gDocs->len == 1)
	{
		gSet.sampleShown = 1;
		saveSettings();
		docLoadSample();
	}
	if (d == gCur) { refreshDocUi(); gtk_widget_grab_focus(d->view); }
	if (!gRecoveryOffered && !gNoSave) { gRecoveryOffered = TRUE; docOfferRecovery(); }
}

/* WebKit passes strings and numbers to the page, not lists or booleans: those travel as JSON. */
static char* jsonText(JsonNode* n)
{
	char* t = json_to_string(n, FALSE);
	json_node_unref(n);
	return t;
}

static void wikiNames(Doc* d, JsonObject* m)
{
	JsonNode* n = json_object_get_member(m, "names");
	JsonObject* found;
	char* dir = d->path ? g_path_get_dirname(d->path) : NULL;
	char* text;

	if (!n || !JSON_NODE_HOLDS_ARRAY(n)) { g_free(dir); return; }
	found = json_object_new();
	for (guint i = 0; i < json_array_get_length(json_node_get_array(n)); i++)
	{
		const char* name = json_array_get_string_element(json_node_get_array(n), i);
		char* f = name ? wikiResolve(name, dir, gSet.folders) : NULL;
		if (name) json_object_set_boolean_member(found, name, f != NULL);
		g_free(f);
	}
	text = jsonText(json_node_init_object(json_node_alloc(), found));
	js(d, "mdApp.wikiState(JSON.parse(found))", jsArgs("s", "found", text), NULL, NULL);
	json_object_unref(found);
	g_free(text);
	g_free(dir);
}

static void findFile(Doc* d, const char* name)
{
	char* dir = d->path ? g_path_get_dirname(d->path) : NULL;
	char* f = wikiFindFile(name, dir, gSet.folders);
	char* url = f ? docUrl(f) : NULL;

	js(d, "mdApp.fileFound(name, url || null)", jsArgs("ss", "name", name, "url", url), NULL, NULL);
	g_free(url);
	g_free(f);
	g_free(dir);
}

static void wikiLink(Doc* d, const char* name)
{
	char* dir = d->path ? g_path_get_dirname(d->path) : NULL;
	char* f;

	wikiForget();
	f = wikiResolve(name, dir, gSet.folders);
	if (f) docOpen(f, FALSE);
	else
	{
		char* key = wikiKey(name);
		char* m = TR(S_WIKI_MISSING, key);
		flash(m);
		g_free(m);
		g_free(key);
	}
	g_free(f);
	g_free(dir);
}

static void spellCheck(Doc* d, JsonObject* m)
{
	JsonNode* n = json_object_get_member(m, "words");
	JsonArray* badList;
	GPtrArray* bad;
	char *words, *badText;

	if (!n || !JSON_NODE_HOLDS_ARRAY(n)) return;
	bad = spellBad(json_node_get_array(n));
	badList = json_array_new();
	for (guint i = 0; i < bad->len; i++) json_array_add_string_element(badList, bad->pdata[i]);
	words = json_to_string(n, FALSE);
	badText = jsonText(json_node_init_array(json_node_alloc(), badList));
	js(d, "mdApp.spellResult(JSON.parse(words), JSON.parse(bad))", jsArgs("ss", "words", words, "bad", badText), NULL, NULL);
	json_array_unref(badList);
	g_free(words);
	g_free(badText);
	g_ptr_array_unref(bad);
}

/* ------------------------------------------------------------------ the spelling menu */

static char* gSpellWord;

static void onSpellReplace(GSimpleAction* a, GVariant* p, gpointer data)
{
	(void)a; (void)data;
	if (gCur) js(gCur, "mdApp.spellReplace(text)", jsArgs("s", "text", g_variant_get_string(p, NULL)), NULL, NULL);
}

static void onSpellIgnore(GSimpleAction* a, GVariant* p, gpointer data)
{
	(void)a; (void)p; (void)data;
	if (!gSpellWord) return;
	spellIgnore(gSpellWord);
	docsEach("mdApp.spellAccept(word)", jsArgs("s", "word", gSpellWord));
}

static void onSpellAdd(GSimpleAction* a, GVariant* p, gpointer data)
{
	(void)a; (void)p; (void)data;
	if (!gSpellWord) return;
	spellAddWord(gSpellWord);
	docsEach("mdApp.spellAccept(word)", jsArgs("s", "word", gSpellWord));
}

static void spellMenu(Doc* d, const char* word)
{
	static GSimpleActionGroup* group;
	char** sugg = spellSuggest(word);
	GMenu *m = g_menu_new(), *top = g_menu_new(), *bottom = g_menu_new();
	int x = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(d->view), "px"));
	int y = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(d->view), "py"));

	if (!group)
	{
		static const GActionEntry ENTRIES[] = {
			{ "replace", onSpellReplace, "s", NULL, NULL, { 0 } },
			{ "ignore", onSpellIgnore, NULL, NULL, NULL, { 0 } },
			{ "add", onSpellAdd, NULL, NULL, NULL, { 0 } },
		};
		group = g_simple_action_group_new();
		g_action_map_add_action_entries(G_ACTION_MAP(group), ENTRIES, G_N_ELEMENTS(ENTRIES), NULL);
		gtk_widget_insert_action_group(GTK_WIDGET(gWin), "spell", G_ACTION_GROUP(group));
	}
	g_free(gSpellWord);
	gSpellWord = g_strdup(word);
	for (int i = 0; sugg && sugg[i] && i < 8; i++)
	{
		GMenuItem* it = g_menu_item_new(sugg[i], NULL);
		g_menu_item_set_action_and_target_value(it, "spell.replace", g_variant_new_string(sugg[i]));
		g_menu_append_item(top, it);
		g_object_unref(it);
	}
	if (!sugg || !sugg[0]) g_menu_append(top, T(S_SPELL_NO_SUGGESTIONS), "spell.none");
	g_menu_append(bottom, T(S_SPELL_IGNORE), "spell.ignore");
	g_menu_append(bottom, T(S_SPELL_ADD), "spell.add");
	g_menu_append_section(m, NULL, G_MENU_MODEL(top));
	g_menu_append_section(m, NULL, G_MENU_MODEL(bottom));
	popupMenu(d->view, m, x, y);
	g_object_unref(top); g_object_unref(bottom); g_object_unref(m);
	g_strfreev(sugg);
}

void docMessage(Doc* d, JsonObject* m)
{
	const char* type = str(m, "type");

	if (!strcmp(type, "ready")) onReady(d);
	else if (!strcmp(type, "dirty"))
	{
		d->words = (int)num(m, "words");
		d->lastEditSeq = MAX(d->lastEditSeq, num(m, "seq"));
		d->dirty = TRUE;
		if (d->passing) docSetPassing(d, FALSE);   /* typed in: no longer a passing tab */
		refreshTab(d);
		if (d == gCur) refreshDocUi();
		scheduleAutosave(d);
	}
	else if (!strcmp(type, "spell")) spellCheck(d, m);
	else if (!strcmp(type, "outline"))
	{
		if (d->outline) json_node_unref(d->outline);
		d->outline = json_node_copy(json_object_get_member(m, "items"));
		if (d == gCur) outlineShow(d);
	}
	else if (!strcmp(type, "export")) exportWrite(d, m);
	else if (!strcmp(type, "printReady")) webPrint(d);
	else if (!strcmp(type, "link")) openLink(d, str(m, "href"));
	else if (!strcmp(type, "findfile")) findFile(d, str(m, "name"));
	else if (!strcmp(type, "wikinames")) wikiNames(d, m);
	else if (d != gCur) return;         /* the rest is for the tab on screen */
	else if (!strcmp(type, "cmd")) runCommand(str(m, "cmd"));
	else if (!strcmp(type, "find")) findCount((int)num(m, "index"), (int)num(m, "total"));
	else if (!strcmp(type, "lockedHint")) flash(T(d->notUtf8 ? S_NOT_UTF8 : S_LOCKED_HINT));
	else if (!strcmp(type, "wikilink")) wikiLink(d, str(m, "name"));
	else if (!strcmp(type, "spellMenu")) spellMenu(d, str(m, "word"));
}

void docsEach(const char* body, GVariant* args)
{
	if (args) g_variant_ref_sink(args);
	for (guint i = 0; i < gDocs->len; i++)
	{
		Doc* d = gDocs->pdata[i];
		if (d->ready) js(d, body, args ? g_variant_ref(args) : NULL, NULL, NULL);
	}
	if (args) g_variant_unref(args);
}

/* ------------------------------------------------------------------ saving */

typedef struct { guint id; char* target; gboolean automatic; Then then; gpointer data; } Save;

static void tell(Then then, gboolean done, gpointer data)
{
	if (then) then(done, data);
}

static void saveFree(Save* s)
{
	g_free(s->target);
	g_free(s);
}

static void saved(JSCValue* v, gpointer data)
{
	Save* s = data;
	Doc* d = docById(s->id);
	JSCValue *text = NULL, *seq = NULL;
	GError* e = NULL;
	gboolean done = FALSE;

	if (!d) { tell(s->then, FALSE, s->data); saveFree(s); return; }
	d->saving = FALSE;
	if (v && jsc_value_is_object(v)) { text = jsc_value_object_get_property(v, "text"); seq = jsc_value_object_get_property(v, "seq"); }
	if (text && jsc_value_is_string(text))
	{
		char* t = jsc_value_to_string(text);
		if (writeDocument(s->target, t, d->diskText, d->bom, d->crlf, &e))
		{
			const TextForm form = { d->bom, d->crlf, TRUE };
			gboolean moved = g_strcmp0(s->target, d->path) != 0;
			done = TRUE;
			/* the watch sees this write: the same text is not a change */
			noteRead(d, withEndings(t, d->diskText, d->crlf), &form);
			if (moved) { g_free(d->path); d->path = g_strdup(s->target); }
			d->sample = FALSE;
			d->dirty = d->lastEditSeq > (gint64)jsc_value_to_double(seq);   /* typed while saving: saved again shortly */
			if (d->dirty) scheduleAutosave(d);
			watch(d);
			clearDraft(d);
			if (moved)
			{
				char* base = docBase(d->path);
				js(d, "mdApp.setBase(base)", jsArgs("s", "base", base), NULL, NULL);
				g_free(base);
				addRecent(d->path);
				rebuildMenu();
				filesRefresh();
			}
			refreshTab(d);
			if (d == gCur) refreshDocUi();
		}
		else
		{
			char* m = s->automatic ? TR(S_ERR_AUTO_SAVE, e->message) : TR(S_ERR_SAVE, e->message);
			if (s->automatic) flash(m); else showMessage(m);
			g_free(m);
			g_error_free(e);
		}
		g_free(t);
	}
	if (text) g_object_unref(text);
	if (seq) g_object_unref(seq);
	tell(s->then, done, s->data);       /* last: it may close the document */
	saveFree(s);
}

/* untouched blocks keep their original Markdown; the text is taken and marked as saved in one
 * call, and seq says which edit it holds */
static void saveTo(Doc* d, const char* target, gboolean automatic, Then then, gpointer data)
{
	Save* s = g_new0(Save, 1);
	s->id = d->id;
	s->target = g_strdup(target);
	s->automatic = automatic;
	s->then = then;
	s->data = data;
	d->saving = TRUE;
	js(d, "return mdApp.takeForSave()", NULL, saved, s);
}

typedef struct { guint id; Then then; gpointer data; } SaveAs;

static void saveChosen(GObject* src, GAsyncResult* res, gpointer data)
{
	SaveAs* sa = data;
	GFile* f = gtk_file_dialog_save_finish(GTK_FILE_DIALOG(src), res, NULL);
	Doc* d = docById(sa->id);
	char* path = f ? g_file_get_path(f) : NULL;
	Doc* other = path ? docByPath(path) : NULL;

	if (path && d && other && other != d)
	{
		/* two tabs of one file would write over each other */
		char* name = g_path_get_basename(path);
		char* m = TR(S_OPEN_IN_OTHER_TAB, name);
		showMessage(m);
		g_free(m);
		g_free(name);
		tell(sa->then, FALSE, sa->data);
	}
	else if (path && d && d->notUtf8 && other == d) { flash(T(S_NOT_UTF8)); tell(sa->then, FALSE, sa->data); }
	else if (path && d) saveTo(d, path, FALSE, sa->then, sa->data);
	else tell(sa->then, FALSE, sa->data);
	g_free(path);
	if (f) g_object_unref(f);
	g_free(sa);
}

/* The question when a file with unsaved changes was also changed by another program: Keep my
 * changes (0) or Reload (1); cancel is the answer of Escape and of closing it. */
static void askKeepMine(Doc* d, int cancel, void (*answer)(int, gpointer), gpointer data)
{
	char* name = g_path_get_basename(d->path);
	char* text = TR(S_CHANGED_ON_DISK, name);
	const char* buttons[] = { T(S_KEEP_MINE), T(S_RELOAD_BTN), NULL };
	askWithCancel(APP_NAME, text, buttons, 1, cancel, answer, data);
	g_free(text);
	g_free(name);
}

static void reloadNow(Doc* d);
static void changeDone(Doc* d, gboolean reloaded);

/* The answer when the file to save was changed on disk: over it, reloaded, or neither (Escape). */
static void onSaveOver(int choice, gpointer data)
{
	SaveAs* sa = data;
	Doc* d = docById(sa->id);

	if (d) d->askingSave = FALSE;
	if (d && d->path && choice == 1) { tell(sa->then, FALSE, sa->data); reloadNow(d); }
	else if (d && d->path && choice < 0)
	{
		/* diskText stays as it was, so the next save asks again. An autosave that was waiting would
		 * ask at once: it waits for the next edit. */
		changeDone(d, FALSE);
		if (d->autosave) { g_source_remove(d->autosave); d->autosave = 0; }
		tell(sa->then, FALSE, sa->data);
	}
	else if (d && d->path)
	{
		/* asked about this version: the save goes over it */
		char* now = readDocument(d->path, NULL, NULL);
		if (now) { g_free(d->diskText); d->diskText = now; }
		changeDone(d, FALSE);
		saveTo(d, d->path, FALSE, sa->then, sa->data);
	}
	else tell(sa->then, FALSE, sa->data);
	g_free(sa);
}

static void saveWith(Doc* d, gboolean dialog, Then then, gpointer data)
{
	GtkFileDialog* fd;
	SaveAs* sa;
	char* name;

	if (!d->ready) { tell(then, FALSE, data); return; }
	sa = g_new0(SaveAs, 1);
	sa->id = d->id;
	sa->then = then;
	sa->data = data;
	if (!dialog && d->path && !d->sample)
	{
		char* now = d->diskText ? readDocument(d->path, NULL, NULL) : NULL;
		if (d->notUtf8) { flash(T(S_NOT_UTF8)); tell(then, FALSE, data); g_free(sa); }   /* its text is not the file's */
		else if (now && strcmp(now, d->diskText))
		{
			/* a change the watch did not tell (some network folders), or one it is still looking at: the same
			 * question as for one it told, and its answer stands for the watch too (changeStep) */
			d->changePending = TRUE;
			d->askingSave = TRUE;
			askKeepMine(d, -1, onSaveOver, sa);
		}
		else { saveTo(d, d->path, FALSE, then, data); g_free(sa); }
		g_free(now);
		return;
	}
	fd = gtk_file_dialog_new();
	dialogFilter(fd, "Markdown", MARKDOWN_EXT);
	if (d->path)
	{
		GFile* f = g_file_new_for_path(d->path);
		gtk_file_dialog_set_initial_file(fd, f);
		g_object_unref(f);
	}
	else
	{
		const char* docs = g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS);
		GFile* dir = g_file_new_for_path(docs ? docs : g_get_home_dir());
		name = g_strconcat(T(S_UNTITLED), ".md", NULL);
		gtk_file_dialog_set_initial_folder(fd, dir);
		gtk_file_dialog_set_initial_name(fd, name);
		g_free(name);
		g_object_unref(dir);
	}
	gtk_file_dialog_save(fd, gWin, NULL, saveChosen, sa);
	g_object_unref(fd);
}

void docSave(Doc* d, gboolean dialog)
{
	saveWith(d, dialog, NULL, NULL);
}

/* ------------------------------------------------------------------ autosave */

static gboolean diskUnchanged(Doc* d)
{
	char* now = readDocument(d->path, NULL, NULL);
	gboolean same = now && !g_strcmp0(now, d->diskText);
	g_free(now);
	return same;
}

static gboolean canAutosave(Doc* d)
{
	return gSet.autoSave && d->ready && d->path && !d->sample && !d->notUtf8 && !d->saving && !d->changePending && diskUnchanged(d);
}

static gboolean autosaveNow(gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));

	if (!d) return G_SOURCE_REMOVE;
	d->autosave = 0;
	if (!d->dirty || !d->path) return G_SOURCE_REMOVE;
	if (d->saving || d->changePending) scheduleAutosave(d);   /* busy: later */
	else if (canAutosave(d)) saveTo(d, d->path, TRUE, NULL, NULL);
	else if (!g_file_test(d->path, G_FILE_TEST_EXISTS)) flash(T(S_AUTO_SAVE_GONE));
	else if (!diskUnchanged(d)) noticeChange(d);   /* a change the watch did not tell: asked about */
	return G_SOURCE_REMOVE;
}

static void scheduleAutosave(Doc* d)
{
	if (!gSet.autoSave || !d->path) return;
	if (d->autosave) g_source_remove(d->autosave);   /* restarts with every edit */
	d->autosave = g_timeout_add(AUTOSAVE_MS, autosaveNow, GUINT_TO_POINTER(d->id));
}

void docAutosaveAll(void)
{
	for (guint i = 0; i < gDocs->len; i++)
		if (((Doc*)gDocs->pdata[i])->dirty) scheduleAutosave(gDocs->pdata[i]);
}

/* ------------------------------------------------------------------ live reload */

static void changeStep(Doc* d);

static gboolean changeLater(gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));
	if (d) changeStep(d);
	return G_SOURCE_REMOVE;
}

/* Looks at the file again a moment later, when the other program has finished writing. */
static void changeRetry(Doc* d)
{
	g_timeout_add(250, changeLater, GUINT_TO_POINTER(d->id));
}

/* The file changed on disk; looked at a moment later, once, however many writes come meanwhile. */
static void noticeChange(Doc* d)
{
	if (d != gCur) { d->changedOnDisk = TRUE; return; }
	if (d->changePending) { d->changeAgain = TRUE; return; }   /* a burst of writes: read once more at the end */
	d->changePending = TRUE;
	changeRetry(d);
}

static void changeDone(Doc* d, gboolean reloaded)
{
	d->changePending = d->changeAgain = FALSE;
	if (reloaded && d == gCur) flash(T(S_RELOADED));
}

static void reloaded(JSCValue* v, gpointer data)
{
	Doc* d = data;
	(void)v;
	askWords(d);
	refreshTab(d);
	if (d == gCur) refreshDocUi();
	if (d->changeAgain) changeRetry(d);
	else changeDone(d, TRUE);
}

static void reloadNow(Doc* d)
{
	TextForm form;
	char* text = readDocument(d->path, &form, NULL);

	if (!text) { d->changeAgain = TRUE; changeRetry(d); return; }
	noteRead(d, text, &form);
	d->dirty = FALSE;
	js(d, "return mdApp.reload(text)", jsArgs("s", "text", text), reloaded, d);
}

static void onChangedAnswer(int choice, gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));

	if (!d) return;
	if (choice != 1)
	{
		/* asked about this version; a newer one asks again */
		char* now = readDocument(d->path, NULL, NULL);
		if (now) { g_free(d->diskText); d->diskText = now; }
		changeDone(d, FALSE);
		return;
	}
	reloadNow(d);
}

static void changeStep(Doc* d)
{
	char* now;

	/* a save by hand is asking about this change itself, or its answer already settled it */
	if (d->askingSave || !d->changePending) return;
	d->changeAgain = FALSE;
	if (!d->path || !g_file_test(d->path, G_FILE_TEST_EXISTS)) { changeDone(d, FALSE); return; }
	if (d != gCur) { d->changedOnDisk = TRUE; changeDone(d, FALSE); return; }   /* handled when its tab is shown */
	now = readDocument(d->path, NULL, NULL);
	if (!now) { d->changeAgain = TRUE; changeRetry(d); return; }
	/* our own save, or a touch without a change: the text is compared, not the time */
	if (!g_strcmp0(now, d->diskText))
	{
		g_free(now);
		if (d->changeAgain) changeRetry(d);
		else changeDone(d, FALSE);
		return;
	}
	g_free(now);
	if (d->dirty) askKeepMine(d, 0, onChangedAnswer, GUINT_TO_POINTER(d->id));
	else reloadNow(d);
}

static gboolean possiblyGone(gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));

	if (!d || !d->path) return G_SOURCE_REMOVE;
	if (g_file_test(d->path, G_FILE_TEST_EXISTS)) noticeChange(d);
	else if (d == gCur) flash(T(S_DELETED_ON_DISK));
	return G_SOURCE_REMOVE;
}

static void onFileEvent(GFileMonitor* m, GFile* f, GFile* other, GFileMonitorEvent ev, gpointer data)
{
	Doc* d = docById(GPOINTER_TO_UINT(data));

	(void)f; (void)other;
	if (!d || d->monitor != m) return;
	/* deleted or renamed away: a save by replacement brings it back a moment later */
	if (ev == G_FILE_MONITOR_EVENT_DELETED || ev == G_FILE_MONITOR_EVENT_MOVED_OUT || ev == G_FILE_MONITOR_EVENT_RENAMED)
	{
		g_timeout_add(600, possiblyGone, GUINT_TO_POINTER(d->id));
		return;
	}
	if (ev == G_FILE_MONITOR_EVENT_CHANGED || ev == G_FILE_MONITOR_EVENT_CREATED || ev == G_FILE_MONITOR_EVENT_MOVED_IN
	    || ev == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT) noticeChange(d);
}

static void watch(Doc* d)
{
	GFile* f;

	if (d->monitor) { g_file_monitor_cancel(d->monitor); g_clear_object(&d->monitor); }
	if (!d->path) return;
	f = g_file_new_for_path(d->path);
	d->monitor = g_file_monitor_file(f, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL);
	if (d->monitor)
	{
		g_file_monitor_set_rate_limit(d->monitor, 100);
		g_signal_connect(d->monitor, "changed", G_CALLBACK(onFileEvent), GUINT_TO_POINTER(d->id));
	}
	g_object_unref(f);
}

/* A file or folder renamed or moved in the Files panel: the documents inside it follow. */
void docMoved(const char* from, const char* to)
{
	for (guint i = 0; i < gDocs->len; i++)
	{
		Doc* d = gDocs->pdata[i];
		char *now, *base;
		if (!d->path || !pathInside(d->path, from)) continue;
		now = g_strconcat(to, d->path + strlen(from), NULL);
		g_free(d->path);
		d->path = now;
		watch(d);
		base = docBase(now);
		js(d, "mdApp.setBase(base)", jsArgs("s", "base", base), NULL, NULL);
		g_free(base);
		refreshTab(d);
	}
	if (gCur) refreshDocUi();
}

/* ------------------------------------------------------------------ recovery drafts */

static char* draftFile(const char* id, const char* ext)
{
	char* name = g_strconcat(id, ext, NULL);
	char* f = g_build_filename(gStateDir, "recovery", name, NULL);
	g_free(name);
	return f;
}

static void clearDraft(Doc* d)
{
	char* md = draftFile(d->recoveryId, ".md");
	char* ini = draftFile(d->recoveryId, ".ini");
	g_unlink(md);
	g_unlink(ini);
	g_free(md);
	g_free(ini);
}

static void draftTaken(JSCValue* v, gpointer data)
{
	Doc* d = data;
	char *dir, *md, *ini, *text;
	GKeyFile* k;

	if (!v || !jsc_value_is_string(v) || !d->dirty || gNoSave) return;
	dir = g_build_filename(gStateDir, "recovery", NULL);
	if (g_mkdir_with_parents(dir, 0700) != 0) { g_free(dir); return; }
	md = draftFile(d->recoveryId, ".md");
	ini = draftFile(d->recoveryId, ".ini");
	text = jsc_value_to_string(v);
	k = g_key_file_new();
	if (d->path) g_key_file_set_string(k, "draft", "Path", d->path);
	g_key_file_set_integer(k, "draft", "Pid", getpid());
	g_key_file_set_int64(k, "draft", "Time", g_get_real_time() / G_USEC_PER_SEC);
	if (g_file_set_contents_full(md, text, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL)) g_key_file_save_to_file(k, ini, NULL);
	g_key_file_free(k);
	g_free(text); g_free(md); g_free(ini); g_free(dir);
}

static gboolean quitNow(gpointer data)
{
	(void)data;
	g_application_quit(G_APPLICATION(gApp));
	return G_SOURCE_REMOVE;
}

static gboolean draftsTick(gpointer data);

/* Told to end (the session closes, or kill): what was typed goes to the drafts first, which the
 * pages answer in a moment, and the next start offers them. */
static gboolean onTerminate(gpointer data)
{
	(void)data;
	draftsTick(NULL);
	g_timeout_add(800, quitNow, NULL);
	return G_SOURCE_REMOVE;
}

static gboolean draftsTick(gpointer data)
{
	(void)data;
	for (guint i = 0; i < gDocs->len; i++)
	{
		Doc* d = gDocs->pdata[i];
		if (d->dirty && d->ready) js(d, "return mdApp.getMarkdownPreserving()", NULL, draftTaken, d);
	}
	return G_SOURCE_CONTINUE;
}

typedef struct { char* id; char* path; char* text; } Draft;

static GPtrArray* gDrafts;

static void offerNext(void);

static void onRecoverAnswer(int choice, gpointer data)
{
	Draft* dr = data;
	char* md = draftFile(dr->id, ".md");
	char* ini = draftFile(dr->id, ".ini");

	if (choice == 1)
	{
		/* the tab of that file when it is open already (Reopen tabs at start): two would save over each other */
		Doc* d = dr->path ? docByPath(dr->path) : NULL;
		if (!d) d = gCur && !gCur->path && !gCur->pendingPath && !gCur->dirty ? gCur : docNew();
		g_free(d->path);
		d->path = dr->path;
		dr->path = NULL;
		g_clear_pointer(&d->pendingPath, g_free);
		g_clear_pointer(&d->pendingText, g_free);
		d->sample = FALSE;
		if (d->path)
		{
			TextForm form = { FALSE, FALSE, TRUE };
			char* text = readDocument(d->path, &form, NULL);
			noteRead(d, text, &form);
			watch(d);
		}
		if (d->ready) { pageLoad(d, dr->text, d->path); d->dirty = TRUE; }
		else { d->pendingText = dr->text; dr->text = NULL; d->dirty = TRUE; }
		docShow(d);
		refreshTab(d);
		refreshDocUi();
		flash(T(S_RECOVERED));
	}
	if (choice >= 0)                    /* Escape keeps the draft: it is offered again at the next start */
	{
		g_unlink(md);
		g_unlink(ini);
	}
	g_free(md); g_free(ini);
	g_free(dr->id); g_free(dr->path); g_free(dr->text);
	g_free(dr);
	offerNext();
}

static void offerNext(void)
{
	Draft* dr;
	char *name, *when, *text;
	GDateTime* t;
	char* ini;
	GKeyFile* k;
	const char* buttons[] = { T(S_DONT_RECOVER), T(S_RECOVER_BTN), NULL };

	if (!gDrafts || !gDrafts->len) return;
	dr = g_new0(Draft, 1);
	dr->id = g_ptr_array_steal_index(gDrafts, 0);
	ini = draftFile(dr->id, ".ini");
	k = g_key_file_new();
	g_key_file_load_from_file(k, ini, G_KEY_FILE_NONE, NULL);
	dr->path = g_key_file_get_string(k, "draft", "Path", NULL);
	t = g_date_time_new_from_unix_local(g_key_file_get_int64(k, "draft", "Time", NULL));
	when = g_date_time_format(t, "%x %X");
	{
		char* md = draftFile(dr->id, ".md");
		g_file_get_contents(md, &dr->text, NULL, NULL);
		g_free(md);
	}
	name = dr->path ? g_path_get_basename(dr->path) : g_strdup(T(S_UNTITLED));
	text = TR(S_RECOVER, name, when);
	if (dr->text) askWithCancel(APP_NAME, text, buttons, 1, -1, onRecoverAnswer, dr);
	else onRecoverAnswer(0, dr);
	g_free(text); g_free(name); g_free(when);
	g_date_time_unref(t);
	g_key_file_free(k);
	g_free(ini);
}

/* Whether a process is a running Vigia: after a restart another program may have its number. */
static gboolean vigiaRuns(int pid)
{
	char* f = g_strdup_printf("/proc/%d/comm", pid);
	char* comm = NULL;
	gboolean runs = pid > 0 && kill(pid, 0) == 0;

	if (runs && g_file_get_contents(f, &comm, NULL, NULL)) runs = !strcmp(g_strstrip(comm), "vigia");
	g_free(comm);
	g_free(f);
	return runs;
}

/* The drafts left by a Vigia that is no longer running, offered one by one; a draft taken opens
 * in a tab marked as modified, and both files of a draft go once it is answered. */
static void docOfferRecovery(void)
{
	char* dir = g_build_filename(gStateDir, "recovery", NULL);
	GDir* gd = g_dir_open(dir, 0, NULL);
	const char* name;

	g_timeout_add_seconds(DRAFT_SECONDS, draftsTick, NULL);
	g_unix_signal_add(SIGTERM, onTerminate, NULL);
	if (!gd) { g_free(dir); return; }
	gDrafts = listNew();
	while ((name = g_dir_read_name(gd)))
	{
		char *ini, *id;
		GKeyFile* k;
		int pid;
		if (!g_str_has_suffix(name, ".ini")) continue;
		id = g_strndup(name, strlen(name) - 4);
		ini = draftFile(id, ".ini");
		k = g_key_file_new();
		g_key_file_load_from_file(k, ini, G_KEY_FILE_NONE, NULL);
		pid = g_key_file_get_integer(k, "draft", "Pid", NULL);
		/* a draft of a Vigia still running stays with it */
		if (pid != getpid() && vigiaRuns(pid)) g_free(id);
		else g_ptr_array_add(gDrafts, id);
		g_key_file_free(k);
		g_free(ini);
	}
	g_dir_close(gd);
	g_free(dir);
	offerNext();
}

/* ------------------------------------------------------------------ closing */

static void closeNow(Doc* d)
{
	int page = gtk_notebook_page_num(GTK_NOTEBOOK(gNotebook), d->view);

	if (d->path && !d->sample)
	{
		if (!gClosed) gClosed = listNew();
		g_ptr_array_add(gClosed, g_strdup(d->path));
		while (gClosed->len > MAX_CLOSED) g_ptr_array_remove_index(gClosed, 0);
	}
	clearDraft(d);
	if (d->monitor) { g_file_monitor_cancel(d->monitor); g_clear_object(&d->monitor); }
	if (d->autosave) g_source_remove(d->autosave);
	g_object_set_data(G_OBJECT(d->view), "doc", NULL);
	/* a call still running on the page keeps it alive a moment after the tab: nothing it sends
	 * may reach the freed document */
	g_signal_handlers_disconnect_by_data(webkit_web_view_get_user_content_manager(WEBKIT_WEB_VIEW(d->view)), d);
	g_signal_handlers_disconnect_by_data(d->view, d);
	g_ptr_array_remove(gDocs, d);
	if (gCur == d) gCur = NULL;
	gtk_notebook_remove_page(GTK_NOTEBOOK(gNotebook), page);
	if (d->outline) json_node_unref(d->outline);
	g_free(d->path); g_free(d->diskText); g_free(d->recoveryId); g_free(d->pendingPath); g_free(d->pendingText);
	g_free(d);
	if (!gDocs->len && !gtk_widget_in_destruction(GTK_WIDGET(gWin))) docNew();
}

/* A file or folder deleted in the Files panel: the tabs of what it held close without saving (no
 * autosave, no draft), or a save would bring the file back; so does a tab whose file is still
 * waiting for its page. */
void docDeleted(const char* path)
{
	for (guint i = gDocs->len; i-- > 0;)
	{
		Doc* d = gDocs->pdata[i];
		const char* p = d->path ? d->path : d->pendingPath;
		if (p && pathInside(p, path)) closeNow(d);
	}
}

typedef struct { guint id; Then then; gpointer data; } Closing;

static void askSave(Doc* d, Closing* c);

static void closeEnd(Closing* c, gboolean close)
{
	Doc* d = docById(c->id);
	if (d && close) closeNow(d);
	tell(c->then, close, c->data);
	g_free(c);
}

/* After Save in the question: a save that failed has said why, and the tab stays. */
static void closeSaved(gboolean done, gpointer data)
{
	closeEnd(data, done);
}

/* After the autosave of a tab that closes: when it could not write, the question decides. */
static void closeAutosaved(gboolean done, gpointer data)
{
	Closing* c = data;
	Doc* d = docById(c->id);
	if (done || !d) closeEnd(c, TRUE);
	else askSave(d, c);
}

static void onAskSave(int choice, gpointer data)
{
	Closing* c = data;
	Doc* d = docById(c->id);

	if (!d || choice == 1 || choice < 0) closeEnd(c, FALSE);   /* Cancel */
	else if (choice == 0) closeEnd(c, TRUE);                   /* Don't save */
	else saveWith(d, FALSE, closeSaved, c);                    /* Save: closes once written */
}

static void askSave(Doc* d, Closing* c)
{
	char* text = TR(S_ASK_SAVE, docTitle(d));
	const char* buttons[] = { T(S_DONT_SAVE), T(S_CANCEL), T(S_SAVE_BTN), NULL };
	docShow(d);
	askWithCancel(APP_NAME, text, buttons, 2, 1, onAskSave, c);
	g_free(text);
}

/* With autosave on, a file with a name is saved without asking, unless another program changed
 * it meanwhile; otherwise: Don't save, Cancel, Save. "then" runs once the tab is gone, or stays. */
void docClose(Doc* d, Then then, gpointer data)
{
	Closing* c = g_new0(Closing, 1);
	c->id = d->id;
	c->then = then;
	c->data = data;
	if (!d->dirty || (d->sample && !d->path)) closeEnd(c, TRUE);
	else if (canAutosave(d)) saveTo(d, d->path, TRUE, closeAutosaved, c);
	else askSave(d, c);
}

typedef struct { GArray* ids; guint next; } CloseList;

static void closeListStep(gboolean done, gpointer data)
{
	CloseList* c = data;
	while (done && c->next < c->ids->len)
	{
		Doc* d = docById(g_array_index(c->ids, guint, c->next++));
		if (d) { docClose(d, closeListStep, c); return; }
	}
	g_array_free(c->ids, TRUE);
	g_free(c);
}

void docCloseList(GArray* ids)
{
	CloseList* c = g_new0(CloseList, 1);
	c->ids = ids;
	closeListStep(TRUE, c);
}

typedef struct { Then then; gpointer data; } CloseAll;

static void closeAllStep(gboolean done, gpointer data)
{
	CloseAll* c = data;
	for (guint i = 0; done && i < gDocs->len; i++)
	{
		Doc* d = gDocs->pdata[i];
		if (d->dirty && !(d->sample && !d->path)) { docClose(d, closeAllStep, c); return; }
	}
	c->then(done, c->data);
	g_free(c);
}

/* Closing the window: every document with changes is saved or asked about, one after the other;
 * a Cancel stops there. The open tabs are noted first, for "Reopen tabs at start". */
void docCloseAll(Then then, gpointer data)
{
	CloseAll* c = g_new0(CloseAll, 1);
	c->then = then;
	c->data = data;
	docStoreTabs();
	closeAllStep(TRUE, c);
}

void docStoreTabs(void)
{
	g_ptr_array_set_size(gSet.openTabs, 0);
	for (int i = 0; i < gtk_notebook_get_n_pages(GTK_NOTEBOOK(gNotebook)); i++)
	{
		GtkWidget* v = gtk_notebook_get_nth_page(GTK_NOTEBOOK(gNotebook), i);
		Doc* d = g_object_get_data(G_OBJECT(v), "doc");
		if (d && d->path) g_ptr_array_add(gSet.openTabs, g_strdup(d->path));
		if (d == gCur) gSet.activeTab = gSet.openTabs->len ? (int)gSet.openTabs->len - 1 : 0;
	}
	saveSettings();
}

void docReopenStored(void)
{
	for (guint i = 0; i < gSet.openTabs->len; i++)
	{
		const char* p = gSet.openTabs->pdata[i];
		if (!docByPath(p) && g_file_test(p, G_FILE_TEST_IS_REGULAR)) docOpen(p, FALSE);
	}
}

void docReopenClosed(void)
{
	char* p;
	if (!gClosed || !gClosed->len) { flash(T(S_TAB_NO_CLOSED)); return; }
	p = g_ptr_array_steal_index(gClosed, gClosed->len - 1);
	docOpen(p, FALSE);
	g_free(p);
}

/* The first tabs: the files of the last session with "Reopen tabs at start" or right after an
 * update, else one empty tab (which shows the sample the very first time). */
void docStartup(void)
{
	guint opened = 0;
	if ((gSet.restoreTabs || updateJustInstalled()) && !gNoSave)
		for (guint i = 0; i < gSet.openTabs->len; i++)
			if (g_file_test(gSet.openTabs->pdata[i], G_FILE_TEST_IS_REGULAR)) { docOpen(gSet.openTabs->pdata[i], FALSE); opened++; }
	if (!opened) docNew();
	else if ((guint)gSet.activeTab < gDocs->len) docShow(gDocs->pdata[gSet.activeTab]);
}
