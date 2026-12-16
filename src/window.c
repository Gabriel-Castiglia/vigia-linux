/**
  window.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The main window: the menus, the formatting toolbar, the tabs, the find bar, the panes on either
  side and the status bar with the zoom. Every command is an action of the window, so the menus,
  the toolbar, the keyboard and the page's own shortcuts (the "cmd" messages) all run the same
  code.
**/

#include "vigia.h"

GtkWindow* gWin;
GtkWidget* gNotebook;

static GtkWidget *gMenuBar, *gToolbar, *gFindBar, *gFindEntry, *gReplaceEntry, *gReplaceBox, *gFindCase, *gFindCountLabel;
static GtkWidget *gReplaceOne, *gReplaceAll;
static GtkWidget *gOuter, *gInner, *gLeft, *gRight;
static GtkWidget *gFilesPane, *gOutlinePane, *gSearchPane;
static GtkWidget *gStatusBar, *gStatus, *gWords, *gZoomScale, *gZoomPct;
static int gLeftSides = 1;              /* 2 while the left panes sit side by side: the width kept is one pane's */
static gboolean gArranging;             /* arrangePanes moves the dividers itself */
static GtkWidget *gSeg[3], *gLockSeg[2], *gAutoBtn;
static GtkWidget* gFormat[20];
static int gFormatCount;
static guint gFlashTimer;
static gboolean gSyncing, gCloseConfirmed;
static int gRightWidth;

static const int WIDTHS[] = { 980, 1280, 1600, 0 };

/* ------------------------------------------------------------------ small helpers */

void showMessage(const char* text)
{
	GtkAlertDialog* d = gtk_alert_dialog_new("%s", APP_NAME);
	gtk_alert_dialog_set_detail(d, text);
	gtk_alert_dialog_set_buttons(d, (const char* const[]){ T(S_CLOSE), NULL });
	gtk_alert_dialog_show(d, gWin);
	g_object_unref(d);
}

typedef struct { void (*answer)(int, gpointer); gpointer data; } Asked;

static void asked(GObject* src, GAsyncResult* res, gpointer data)
{
	Asked* a = data;
	int choice = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(src), res, NULL);
	a->answer(choice, a->data);
	g_free(a);
}

/* A question with buttons; "answer" gets the index of the one pressed. Escape and closing the
 * question give cancel: the index of a button, or -1 for none of them. */
void askWithCancel(const char* title, const char* text, const char* const* buttons, int def, int cancel,
                   void (*answer)(int, gpointer), gpointer data)
{
	GtkAlertDialog* d = gtk_alert_dialog_new("%s", title);
	Asked* a = g_new0(Asked, 1);

	a->answer = answer;
	a->data = data;
	gtk_alert_dialog_set_detail(d, text);
	gtk_alert_dialog_set_buttons(d, buttons);
	gtk_alert_dialog_set_default_button(d, def);
	gtk_alert_dialog_set_cancel_button(d, cancel);
	gtk_alert_dialog_choose(d, gWin, NULL, asked, a);
	g_object_unref(d);
}

/* The same, with the first button for Escape. */
void ask(const char* title, const char* text, const char* const* buttons, int def, void (*answer)(int, gpointer), gpointer data)
{
	askWithCancel(title, text, buttons, def, 0, answer, data);
}

void openUri(const char* uri)
{
	GtkUriLauncher* l = gtk_uri_launcher_new(uri);
	gtk_uri_launcher_launch(l, gWin, NULL, NULL, NULL);
	g_object_unref(l);
}

/* The file manager with the item selected (org.freedesktop.FileManager1, which Nemo, Nautilus,
 * Dolphin and the others provide); GTK falls back to opening the folder. */
void showInFolder(const char* path)
{
	GFile* f = g_file_new_for_path(path);
	GtkFileLauncher* l = gtk_file_launcher_new(f);
	gtk_file_launcher_open_containing_folder(l, gWin, NULL, NULL, NULL);
	g_object_unref(l);
	g_object_unref(f);
}

/* A file in the program the desktop has for it; never run as a program itself. */
void launchFile(const char* path)
{
	GFile* f = g_file_new_for_path(path);
	GtkFileLauncher* l = gtk_file_launcher_new(f);
	gtk_file_launcher_set_always_ask(l, FALSE);
	gtk_file_launcher_launch(l, gWin, NULL, NULL, NULL);
	g_object_unref(l);
	g_object_unref(f);
}

void popupMenu(GtkWidget* at, GMenu* m, double x, double y)
{
	GtkWidget* pop = gtk_popover_menu_new_from_model(G_MENU_MODEL(m));
	gtk_widget_set_parent(pop, at);
	gtk_popover_set_pointing_to(GTK_POPOVER(pop), &(GdkRectangle){ (int)x, (int)y, 1, 1 });
	gtk_popover_set_has_arrow(GTK_POPOVER(pop), FALSE);
	g_signal_connect(pop, "closed", G_CALLBACK(gtk_widget_unparent), NULL);
	gtk_popover_popup(GTK_POPOVER(pop));
}

/* The one kind of file a file dialog offers: a name and its suffixes (".md"), ending with NULL. */
void dialogFilter(GtkFileDialog* fd, const char* name, const char* const* suffixes)
{
	GtkFileFilter* ff = gtk_file_filter_new();
	GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
	gtk_file_filter_set_name(ff, name);
	for (int i = 0; suffixes[i]; i++) gtk_file_filter_add_suffix(ff, suffixes[i] + 1);
	g_list_store_append(filters, ff);
	gtk_file_dialog_set_filters(fd, G_LIST_MODEL(filters));
	g_object_unref(filters);
	g_object_unref(ff);
}

static void tip(GtkWidget* w, const char* text)
{
	gtk_widget_set_tooltip_text(w, text);
	gtk_accessible_update_property(GTK_ACCESSIBLE(w), GTK_ACCESSIBLE_PROPERTY_LABEL, text, -1);
}

static void tipId(GtkWidget* w, int id)
{
	char* t = menuText(id);
	tip(w, t);
	g_free(t);
}

/* ------------------------------------------------------------------ status bar */

static void showStatus(void)
{
	const char* s = !gCur ? "" : gCur->dirty ? T(S_MODIFIED) : gCur->path ? T(S_SAVED) : "";
	char* w = gCur && gCur->ready ? TR(S_WORDS, itos(gCur->words)) : g_strdup("");
	if (!gFlashTimer) gtk_label_set_text(GTK_LABEL(gStatus), s);
	gtk_label_set_text(GTK_LABEL(gWords), w);
	g_free(w);
}

static gboolean flashEnd(gpointer data)
{
	(void)data;
	gFlashTimer = 0;
	showStatus();
	return G_SOURCE_REMOVE;
}

void flash(const char* text)
{
	if (gFlashTimer) g_source_remove(gFlashTimer);
	gtk_label_set_text(GTK_LABEL(gStatus), text);
	gFlashTimer = g_timeout_add_seconds(4, flashEnd, NULL);
}

static void showZoom(void)
{
	char* t = g_strdup_printf("%d %%", (int)(gSet.zoom * 100 + 0.5));
	gSyncing = TRUE;
	gtk_range_set_value(GTK_RANGE(gZoomScale), gSet.zoom * 100);
	gSyncing = FALSE;
	gtk_button_set_label(GTK_BUTTON(gZoomPct), t);
	g_free(t);
}

static void setZoom(double z)
{
	gSet.zoom = CLAMP(z, 0.5, 3.0);
	for (guint i = 0; i < gDocs->len; i++)
		webkit_web_view_set_zoom_level(WEBKIT_WEB_VIEW(((Doc*)gDocs->pdata[i])->view), gSet.zoom);
	saveSettings();
	showZoom();
}

/* ------------------------------------------------------------------ the shown document */

void refreshTab(Doc* d)
{
	char* t = g_strconcat(d->dirty ? "• " : "", docTitle(d), NULL);
	gtk_label_set_text(GTK_LABEL(d->name), t);
	/* an ellipsized label asks for no width at all: only a long name is shortened */
	gtk_label_set_ellipsize(GTK_LABEL(d->name), g_utf8_strlen(t, -1) > 28 ? PANGO_ELLIPSIZE_MIDDLE : PANGO_ELLIPSIZE_NONE);
	gtk_label_set_width_chars(GTK_LABEL(d->name), g_utf8_strlen(t, -1) > 28 ? 28 : -1);
	if (d->passing) gtk_widget_add_css_class(d->name, "passing");
	else gtk_widget_remove_css_class(d->name, "passing");
	gtk_widget_set_tooltip_text(d->tab, d->path ? d->path : docTitle(d));
	g_free(t);
}

static void syncToolbar(void)
{
	gboolean canEdit = gSet.mode != MODE_PREVIEW && !gSet.readOnly;
	gSyncing = TRUE;
	for (int i = 0; i < 3; i++) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gSeg[i]), gSet.mode == i);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gLockSeg[0]), !gSet.readOnly);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gLockSeg[1]), gSet.readOnly);
	gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(gAutoBtn), gSet.autoSave);
	gSyncing = FALSE;
	for (int i = 0; i < gFormatCount; i++) gtk_widget_set_sensitive(gFormat[i], canEdit);
}

void refreshDocUi(void)
{
	char* title;
	const char* name = gCur ? docTitle(gCur) : T(S_UNTITLED);

	if (gProfile) title = g_strdup_printf("%s%s — %s (%s)", gCur && gCur->dirty ? "• " : "", name, APP_NAME, gProfile);
	else title = g_strdup_printf("%s%s — %s", gCur && gCur->dirty ? "• " : "", name, APP_NAME);
	gtk_window_set_title(gWin, title);
	g_free(title);
	for (guint i = 0; gDocs && i < gDocs->len; i++) refreshTab(gDocs->pdata[i]);
	syncToolbar();
	showStatus();
}

/* ------------------------------------------------------------------ find bar */

static void findRun(int step)
{
	const char* q = gtk_editable_get_text(GTK_EDITABLE(gFindEntry));
	if (!gCur) return;
	js(gCur, "mdApp.find(q, cs, step)", jsArgs("sbi", "q", q, "cs", gtk_check_button_get_active(GTK_CHECK_BUTTON(gFindCase)), "step", step), NULL, NULL);
}

void findCount(int index, int total)
{
	char* t;
	if (!*gtk_editable_get_text(GTK_EDITABLE(gFindEntry))) t = g_strdup("");
	else if (total == 0) t = g_strdup(T(S_NO_RESULTS));
	else t = TR(S_OF_COUNT, itos(index + 1), itos(total));
	gtk_label_set_text(GTK_LABEL(gFindCountLabel), t);
	g_free(t);
}

void showFindBar(gboolean replace, const char* query)
{
	gtk_widget_set_visible(gFindBar, TRUE);
	gtk_widget_set_visible(gReplaceBox, replace);
	if (query) gtk_editable_set_text(GTK_EDITABLE(gFindEntry), query);
	gtk_widget_grab_focus(gFindEntry);
	findRun(0);
}

static void hideFindBar(void)
{
	if (!gtk_widget_get_visible(gFindBar)) return;
	gtk_widget_set_visible(gFindBar, FALSE);
	docsEach("mdApp.findClose()", NULL);
	if (gCur) js(gCur, "mdApp.focus()", NULL, NULL, NULL);
}

static void onFindChanged(GtkEditable* e, gpointer d)  { (void)e; (void)d; findRun(0); }
static void onFindPrev(GtkButton* b, gpointer d)       { (void)b; (void)d; findRun(-1); }
static void onFindNext(GtkButton* b, gpointer d)       { (void)b; (void)d; findRun(1); }
static void onFindClose(GtkButton* b, gpointer d)      { (void)b; (void)d; hideFindBar(); }
static void onCaseToggled(GtkCheckButton* c, gpointer d) { (void)c; (void)d; findRun(0); }

static void onReplace(GtkButton* b, gpointer d)
{
	(void)b; (void)d;
	if (gCur) js(gCur, "mdApp.replace(q, cs, r)", jsArgs("sbs", "q", gtk_editable_get_text(GTK_EDITABLE(gFindEntry)),
	             "cs", gtk_check_button_get_active(GTK_CHECK_BUTTON(gFindCase)), "r", gtk_editable_get_text(GTK_EDITABLE(gReplaceEntry))), NULL, NULL);
}

static void replacedAll(JSCValue* v, gpointer data)
{
	(void)data;
	if (v && jsc_value_is_number(v))
	{
		char* t = TR(S_REPLACED, itos(jsc_value_to_int32(v)));
		flash(t);
		g_free(t);
	}
}

static void onReplaceAll(GtkButton* b, gpointer d)
{
	(void)b; (void)d;
	if (gCur) js(gCur, "return mdApp.replaceAll(q, cs, r)", jsArgs("sbs", "q", gtk_editable_get_text(GTK_EDITABLE(gFindEntry)),
	             "cs", gtk_check_button_get_active(GTK_CHECK_BUTTON(gFindCase)), "r", gtk_editable_get_text(GTK_EDITABLE(gReplaceEntry))), replacedAll, NULL);
}

static gboolean onFindKey(GtkEventControllerKey* k, guint key, guint code, GdkModifierType mods, gpointer d)
{
	(void)k; (void)code; (void)d;
	if (key == GDK_KEY_Escape) { hideFindBar(); return TRUE; }
	if (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter) { findRun(mods & GDK_SHIFT_MASK ? -1 : 1); return TRUE; }
	return FALSE;
}

static GtkWidget* iconButton(const char* icon, int tipText, GCallback cb)
{
	GtkWidget* b = gtk_button_new_from_icon_name(icon);
	gtk_widget_add_css_class(b, "flat");
	if (tipText >= 0) tipId(b, tipText);
	g_signal_connect(b, "clicked", cb, NULL);
	return b;
}

static GtkWidget* buildFindBar(void)
{
	GtkWidget* bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkEventController* k = gtk_event_controller_key_new();

	gtk_widget_add_css_class(bar, "findbar");
	gFindEntry = gtk_search_entry_new();
	gtk_widget_set_size_request(gFindEntry, 260, -1);
	g_signal_connect(gFindEntry, "changed", G_CALLBACK(onFindChanged), NULL);
	gtk_event_controller_set_propagation_phase(k, GTK_PHASE_CAPTURE);
	g_signal_connect(k, "key-pressed", G_CALLBACK(onFindKey), NULL);
	gtk_widget_add_controller(bar, k);
	gtk_box_append(GTK_BOX(bar), gFindEntry);
	gtk_box_append(GTK_BOX(bar), iconButton("go-up-symbolic", S_PREV, G_CALLBACK(onFindPrev)));
	gtk_box_append(GTK_BOX(bar), iconButton("go-down-symbolic", S_NEXT, G_CALLBACK(onFindNext)));
	gFindCase = gtk_check_button_new();
	g_signal_connect(gFindCase, "toggled", G_CALLBACK(onCaseToggled), NULL);
	gtk_box_append(GTK_BOX(bar), gFindCase);
	gFindCountLabel = gtk_label_new(NULL);
	gtk_widget_add_css_class(gFindCountLabel, "dim-label");
	gtk_box_append(GTK_BOX(bar), gFindCountLabel);
	gReplaceBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gReplaceEntry = gtk_entry_new();
	gtk_widget_set_size_request(gReplaceEntry, 220, -1);
	gtk_box_append(GTK_BOX(gReplaceBox), gReplaceEntry);
	gReplaceOne = gtk_button_new();
	gReplaceAll = gtk_button_new();
	g_signal_connect(gReplaceOne, "clicked", G_CALLBACK(onReplace), NULL);
	g_signal_connect(gReplaceAll, "clicked", G_CALLBACK(onReplaceAll), NULL);
	gtk_box_append(GTK_BOX(gReplaceBox), gReplaceOne);
	gtk_box_append(GTK_BOX(gReplaceBox), gReplaceAll);
	gtk_box_append(GTK_BOX(bar), gReplaceBox);
	{
		GtkWidget* sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
		gtk_widget_set_hexpand(sp, TRUE);
		gtk_box_append(GTK_BOX(bar), sp);
	}
	gtk_box_append(GTK_BOX(bar), iconButton("window-close-symbolic", S_CLOSE_ESC, G_CALLBACK(onFindClose)));
	gtk_widget_set_visible(bar, FALSE);
	return bar;
}

/* ------------------------------------------------------------------ actions */

/* A command of the editor library (TOAST UI's exec), with its payload as an object. */
void editorExec(const char* cmd, GVariant* payload)
{
	if (!gCur) return;
	js(gCur, "mdApp.exec(cmd, payload)", g_variant_new_parsed("{'cmd': <%s>, 'payload': <%v>}", cmd,
	   payload ? payload : g_variant_new_parsed("@a{sv} {}")), NULL, NULL);
}

static void setMode(int mode)
{
	static const char* const NAMES[] = { "visual", "source", "preview" };
	gSet.mode = mode;
	saveSettings();
	docsEach("mdApp.setMode(mode)", jsArgs("s", "mode", NAMES[mode]));
	refreshDocUi();
	rebuildMenu();
	if (gCur) js(gCur, "mdApp.focus()", NULL, NULL, NULL);
}

static void setReadOnly(gboolean on)
{
	gSet.readOnly = on;
	saveSettings();
	docsLock();
	refreshDocUi();
	rebuildMenu();
	if (!on && gCur) js(gCur, "mdApp.focus()", NULL, NULL, NULL);
}

static void setAutoSave(gboolean on)
{
	gSet.autoSave = on;
	saveSettings();
	flash(T(on ? S_AUTO_SAVE_ON : S_AUTO_SAVE_OFF));
	if (on) docAutosaveAll();
	refreshDocUi();
	rebuildMenu();
}

static void nextTab(int step)
{
	int n = gtk_notebook_get_n_pages(GTK_NOTEBOOK(gNotebook));
	int cur = gtk_notebook_get_current_page(GTK_NOTEBOOK(gNotebook));
	if (n > 1) gtk_notebook_set_current_page(GTK_NOTEBOOK(gNotebook), (cur + step + n) % n);
}

enum { CLOSE_OTHERS, CLOSE_RIGHT, CLOSE_ALL };

/* One after the other, each one with changes asked about; a Cancel stops there. */
static void closeTabs(int which)
{
	int cur = gtk_notebook_page_num(GTK_NOTEBOOK(gNotebook), gCur->view);
	GArray* ids = g_array_new(FALSE, FALSE, sizeof(guint));
	for (int i = 0; i < gtk_notebook_get_n_pages(GTK_NOTEBOOK(gNotebook)); i++)
		if (which == CLOSE_ALL || (i != cur && (which == CLOSE_OTHERS || i > cur)))
		{
			Doc* d = g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(GTK_NOTEBOOK(gNotebook), i)), "doc");
			g_array_append_val(ids, d->id);
		}
	docCloseList(ids);
}

static void openManual(void)
{
	char* name = g_strdup_printf("vigia_guide_%s.pdf", langCode(gLang));
	char* doc = findShared("../doc/vigia");    /* <prefix>/share/doc/vigia: the package's or make install's */
	char* installed = g_build_filename(doc, name, NULL);
	char* local = g_build_filename(gWebDir, "..", "docs", name, NULL);
	if (g_file_test(local, G_FILE_TEST_EXISTS)) launchFile(local);
	else if (g_file_test(installed, G_FILE_TEST_EXISTS)) launchFile(installed);
	else openUri("https://" VIGIA_REPO_STR "#readme");
	g_free(local); g_free(installed); g_free(doc); g_free(name);
}

static void openChosen(GObject* src, GAsyncResult* res, gpointer data)
{
	GListModel* files = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(src), res, NULL);
	(void)data;
	for (guint i = 0; files && i < g_list_model_get_n_items(files); i++)
	{
		GFile* f = g_list_model_get_item(files, i);
		char* p = g_file_get_path(f);
		if (p) docOpen(p, FALSE);
		g_free(p);
		g_object_unref(f);
	}
	if (files) g_object_unref(files);
}

static void pickFiles(void)
{
	GtkFileDialog* fd = gtk_file_dialog_new();
	const char* ext[16];
	int n = 0;

	for (; MARKDOWN_EXT[n] && n < 14; n++) ext[n] = MARKDOWN_EXT[n];
	ext[n++] = ".txt";
	ext[n] = NULL;
	dialogFilter(fd, "Markdown", ext);
	if (gCur && gCur->path)
	{
		char* dir = g_path_get_dirname(gCur->path);
		GFile* f = g_file_new_for_path(dir);
		gtk_file_dialog_set_initial_folder(fd, f);
		g_object_unref(f);
		g_free(dir);
	}
	gtk_file_dialog_open_multiple(fd, gWin, NULL, openChosen, NULL);
	g_object_unref(fd);
}

static void act(GSimpleAction* a, GVariant* p, gpointer data)
{
	const char* name = g_action_get_name(G_ACTION(a));
	(void)data;

	if (!strcmp(name, "new")) docNew();
	else if (!strcmp(name, "open")) pickFiles();
	else if (!strcmp(name, "open-recent")) docOpen(g_variant_get_string(p, NULL), FALSE);
	else if (!strcmp(name, "clear-recent")) { g_ptr_array_set_size(gSet.recent, 0); saveSettings(); rebuildMenu(); }
	else if (!strcmp(name, "open-folder")) pickFolder();
	else if (!strcmp(name, "close-folders")) { g_ptr_array_set_size(gSet.folders, 0); saveSettings(); filesRefresh(); }
	else if (!strcmp(name, "save")) { if (gCur) docSave(gCur, FALSE); }
	else if (!strcmp(name, "save-as")) { if (gCur) docSave(gCur, TRUE); }
	else if (!strcmp(name, "export")) { if (gCur && gCur->ready) exportHtml(gCur); }
	else if (!strcmp(name, "print")) { if (gCur && gCur->ready) js(gCur, "mdApp.preparePrint()", NULL, NULL, NULL); }
	else if (!strcmp(name, "show-in-folder")) { if (gCur && gCur->path) showInFolder(gCur->path); }
	else if (!strcmp(name, "close-tab")) { if (gCur) docClose(gCur, NULL, NULL); }
	else if (!strcmp(name, "close-others")) { if (gCur) closeTabs(CLOSE_OTHERS); }
	else if (!strcmp(name, "close-right")) { if (gCur) closeTabs(CLOSE_RIGHT); }
	else if (!strcmp(name, "close-all")) { if (gCur) closeTabs(CLOSE_ALL); }
	else if (!strcmp(name, "reopen-tab")) docReopenClosed();
	else if (!strcmp(name, "next-tab")) nextTab(1);
	else if (!strcmp(name, "prev-tab")) nextTab(-1);
	else if (!strcmp(name, "quit")) gtk_window_close(gWin);
	else if (!strcmp(name, "undo")) editorExec("undo", NULL);
	else if (!strcmp(name, "redo")) editorExec("redo", NULL);
	else if (!strcmp(name, "find")) showFindBar(FALSE, NULL);
	else if (!strcmp(name, "replace")) showFindBar(TRUE, NULL);
	else if (!strcmp(name, "find-next")) { if (gtk_widget_get_visible(gFindBar)) findRun(1); else showFindBar(FALSE, NULL); }
	else if (!strcmp(name, "find-prev")) { if (gtk_widget_get_visible(gFindBar)) findRun(-1); else showFindBar(FALSE, NULL); }
	else if (!strcmp(name, "spell-langs")) showSpellDialog();
	else if (!strcmp(name, "format")) editorExec(g_variant_get_string(p, NULL), NULL);
	else if (!strcmp(name, "heading")) editorExec("heading", g_variant_new_parsed("{'level': <%i>}", g_variant_get_int32(p)));
	else if (!strcmp(name, "insert")) askInsert(g_variant_get_int32(p));
	else if (!strcmp(name, "search")) { gSet.searchPanel = 1; saveSettings(); arrangePanes(); searchFocus(); }
	else if (!strcmp(name, "layout-picker")) showLayoutDialog();
	else if (!strcmp(name, "theme")) showTheme();
	else if (!strcmp(name, "zoom-in")) setZoom(gSet.zoom + 0.1);
	else if (!strcmp(name, "zoom-out")) setZoom(gSet.zoom - 0.1);
	else if (!strcmp(name, "zoom-reset")) setZoom(1.0);
	else if (!strcmp(name, "guide"))
	{
		char* u = g_strdup_printf("https://docs.github.com/%s/get-started/writing-on-github/getting-started-with-writing-and-formatting-on-github/basic-writing-and-formatting-syntax", langCode(gLang));
		openUri(u);
		g_free(u);
	}
	else if (!strcmp(name, "manual")) openManual();
	else if (!strcmp(name, "sample")) docLoadSample();
	else if (!strcmp(name, "check-updates")) updateCheck(TRUE);
	else if (!strcmp(name, "about")) showAbout();
}

/* The toggles and choices: the state is the setting itself. */
static void actState(GSimpleAction* a, GVariant* v, gpointer data)
{
	const char* name = g_action_get_name(G_ACTION(a));
	(void)data;

	g_simple_action_set_state(a, v);
	if (!strcmp(name, "mode")) setMode(g_variant_get_int32(v));
	else if (!strcmp(name, "read-only")) setReadOnly(g_variant_get_boolean(v));
	else if (!strcmp(name, "autosave")) setAutoSave(g_variant_get_boolean(v));
	else if (!strcmp(name, "restore-tabs"))
	{
		gSet.restoreTabs = g_variant_get_boolean(v);
		saveSettings();
		flash(T(gSet.restoreTabs ? S_RESTORE_TABS_ON : S_RESTORE_TABS_OFF));
	}
	else if (!strcmp(name, "preview-tab")) { gSet.previewTab = g_variant_get_boolean(v); saveSettings(); }
	else if (!strcmp(name, "spell"))
	{
		gSet.spell = g_variant_get_boolean(v);
		saveSettings();
		docsEach("mdApp.setSpell(on)", jsArgs("b", "on", gSet.spell));
	}
	else if (!strcmp(name, "files")) { gSet.filesPanel = g_variant_get_boolean(v); saveSettings(); arrangePanes(); }
	else if (!strcmp(name, "outline")) { gSet.outline = g_variant_get_boolean(v); saveSettings(); arrangePanes(); }
	else if (!strcmp(name, "recent-panel")) { gSet.recentPanel = g_variant_get_boolean(v); saveSettings(); filesRefresh(); }
	else if (!strcmp(name, "sample-in-recent")) { gSet.sampleHidden = !g_variant_get_boolean(v); saveSettings(); rebuildMenu(); }
	else if (!strcmp(name, "startup")) { gSet.startup = g_variant_get_int32(v); saveSettings(); }
	else if (!strcmp(name, "text-width"))
	{
		gSet.textWidth = g_variant_get_int32(v);
		saveSettings();
		docsEach("mdApp.setWidth(px)", jsArgs("i", "px", gSet.textWidth));
	}
	else if (!strcmp(name, "language"))
	{
		gSet.lang = gLang = g_variant_get_int32(v);
		saveSettings();
		applyTexts();
		docsEach("mdApp.setLang(lang)", jsArgs("s", "lang", langCode(gLang)));
	}
	else if (!strcmp(name, "layout"))
	{
		/* the six arrangements of the Layout menu */
		static const int L[6][3] = { { SIDE_LEFT, SIDE_LEFT, 1 }, { SIDE_LEFT, SIDE_LEFT, 0 }, { SIDE_LEFT, SIDE_RIGHT, 1 },
		                             { SIDE_RIGHT, SIDE_LEFT, 1 }, { SIDE_RIGHT, SIDE_RIGHT, 1 }, { SIDE_RIGHT, SIDE_RIGHT, 0 } };
		int i = g_variant_get_int32(v);
		gSet.filesSide = L[i][0]; gSet.outlineSide = L[i][1]; gSet.sideRows = L[i][2];
		gSet.filesPanel = gSet.outline = 1;
		saveSettings();
		arrangePanes();
		rebuildMenu();
	}
}

/* The page's shortcuts (app.js) arrive as "cmd" messages, with names of their own. */
void runCommand(const char* cmd)
{
	static const char* const MAP[][2] = {
		{ "new", "new" }, { "open", "open" }, { "save", "save" }, { "saveas", "save-as" }, { "print", "print" },
		{ "close", "close-tab" }, { "find", "find" }, { "replace", "replace" }, { "findnext", "find-next" },
		{ "findprev", "find-prev" }, { "search", "search" }, { "nexttab", "next-tab" }, { "prevtab", "prev-tab" },
		{ "reopentab", "reopen-tab" }, { "manual", "manual" }, { "zoom+", "zoom-in" }, { "zoom-", "zoom-out" },
		{ "zoom0", "zoom-reset" },
	};
	GActionMap* m = G_ACTION_MAP(gWin);

	if (!strcmp(cmd, "findclose")) { hideFindBar(); return; }
	if (!strcmp(cmd, "outline")) { g_action_change_state(g_action_map_lookup_action(m, "outline"), g_variant_new_boolean(!gSet.outline)); return; }
	if (!strcmp(cmd, "files")) { g_action_change_state(g_action_map_lookup_action(m, "files"), g_variant_new_boolean(!gSet.filesPanel)); return; }
	if (!strcmp(cmd, "readonly")) { g_action_change_state(g_action_map_lookup_action(m, "read-only"), g_variant_new_boolean(!gSet.readOnly)); return; }
	if (g_str_has_prefix(cmd, "mode") && cmd[4] >= '1' && cmd[4] <= '3')
	{
		g_action_change_state(g_action_map_lookup_action(m, "mode"), g_variant_new_int32(cmd[4] - '1'));
		return;
	}
	for (unsigned i = 0; i < G_N_ELEMENTS(MAP); i++)
		if (!strcmp(cmd, MAP[i][0])) { g_action_group_activate_action(G_ACTION_GROUP(gWin), MAP[i][1], NULL); return; }
}

static int layoutIndex(void)
{
	if (gSet.filesSide == SIDE_LEFT && gSet.outlineSide == SIDE_LEFT) return gSet.sideRows ? 0 : 1;
	if (gSet.filesSide == SIDE_LEFT) return 2;
	if (gSet.outlineSide == SIDE_LEFT) return 3;
	return gSet.sideRows ? 4 : 5;
}

static void addActions(void)
{
	static const char* const PLAIN[] = {
		"new", "open", "open-folder", "close-folders", "save", "save-as", "export", "print", "show-in-folder",
		"close-tab", "close-others", "close-right", "close-all", "reopen-tab", "next-tab", "prev-tab", "quit",
		"undo", "redo", "find", "replace", "find-next", "find-prev", "spell-langs", "search", "layout-picker",
		"theme", "zoom-in", "zoom-out", "zoom-reset", "guide", "manual", "sample", "check-updates", "about",
		"clear-recent",
	};
	static const char* const WITH_STRING[] = { "open-recent", "format" };
	static const char* const WITH_INT[] = { "heading", "insert" };
	struct { const char* name; GVariant* state; } st[] = {
		{ "mode", g_variant_new_int32(gSet.mode) }, { "read-only", g_variant_new_boolean(gSet.readOnly) },
		{ "autosave", g_variant_new_boolean(gSet.autoSave) }, { "restore-tabs", g_variant_new_boolean(gSet.restoreTabs) },
		{ "preview-tab", g_variant_new_boolean(gSet.previewTab) }, { "spell", g_variant_new_boolean(gSet.spell) },
		{ "files", g_variant_new_boolean(gSet.filesPanel) }, { "outline", g_variant_new_boolean(gSet.outline) },
		{ "recent-panel", g_variant_new_boolean(gSet.recentPanel) }, { "sample-in-recent", g_variant_new_boolean(!gSet.sampleHidden) },
		{ "startup", g_variant_new_int32(gSet.startup) }, { "text-width", g_variant_new_int32(gSet.textWidth) },
		{ "language", g_variant_new_int32(gSet.lang) }, { "layout", g_variant_new_int32(layoutIndex()) },
	};

	for (unsigned i = 0; i < G_N_ELEMENTS(PLAIN); i++)
	{
		GSimpleAction* a = g_simple_action_new(PLAIN[i], NULL);
		g_signal_connect(a, "activate", G_CALLBACK(act), NULL);
		g_action_map_add_action(G_ACTION_MAP(gWin), G_ACTION(a));
		g_object_unref(a);
	}
	for (unsigned i = 0; i < G_N_ELEMENTS(WITH_STRING) + G_N_ELEMENTS(WITH_INT); i++)
	{
		gboolean s = i < G_N_ELEMENTS(WITH_STRING);
		GSimpleAction* a = g_simple_action_new(s ? WITH_STRING[i] : WITH_INT[i - G_N_ELEMENTS(WITH_STRING)], s ? G_VARIANT_TYPE_STRING : G_VARIANT_TYPE_INT32);
		g_signal_connect(a, "activate", G_CALLBACK(act), NULL);
		g_action_map_add_action(G_ACTION_MAP(gWin), G_ACTION(a));
		g_object_unref(a);
	}
	for (unsigned i = 0; i < G_N_ELEMENTS(st); i++)
	{
		GSimpleAction* a = g_simple_action_new_stateful(st[i].name, g_variant_is_of_type(st[i].state, G_VARIANT_TYPE_BOOLEAN) ? NULL : G_VARIANT_TYPE_INT32, st[i].state);
		g_signal_connect(a, "change-state", G_CALLBACK(actState), NULL);
		g_action_map_add_action(G_ACTION_MAP(gWin), G_ACTION(a));
		g_object_unref(a);
	}
}

static void addAccels(void)
{
	static const char* const ACCELS[][3] = {
		{ "win.new", "<Control>n", NULL }, { "win.open", "<Control>o", NULL }, { "win.save", "<Control>s", NULL },
		{ "win.save-as", "<Control><Shift>s", NULL }, { "win.print", "<Control>p", NULL }, { "win.close-tab", "<Control>w", NULL },
		{ "win.reopen-tab", "<Control><Shift>t", NULL }, { "win.find", "<Control>f", NULL }, { "win.replace", "<Control>h", NULL },
		{ "win.find-next", "F3", NULL }, { "win.find-prev", "<Shift>F3", NULL }, { "win.files", "<Control><Shift>e", NULL },
		{ "win.outline", "<Control><Shift>o", NULL }, { "win.search", "<Control><Shift>f", NULL },
		{ "win.read-only", "<Control><Shift>l", NULL }, { "win.mode(0)", "<Control>1", NULL }, { "win.mode(1)", "<Control>2", NULL },
		{ "win.mode(2)", "<Control>3", NULL }, { "win.zoom-in", "<Control>plus", "<Control>equal" },
		{ "win.zoom-out", "<Control>minus", NULL }, { "win.zoom-reset", "<Control>0", NULL },
		{ "win.next-tab", "<Control>Tab", "<Control>Page_Down" }, { "win.prev-tab", "<Control><Shift>Tab", "<Control>Page_Up" },
		{ "win.manual", "F1", NULL }, { "win.quit", "<Control>q", NULL },
	};
	for (unsigned i = 0; i < G_N_ELEMENTS(ACCELS); i++)
	{
		const char* keys[] = { ACCELS[i][1], ACCELS[i][2], NULL };
		gtk_application_set_accels_for_action(gApp, ACCELS[i][0], keys);
	}
}

/* ------------------------------------------------------------------ menus */

static void item(GMenu* m, int label, const char* action)
{
	g_menu_append(m, T(label), action);
}

GMenu* menuSection(GMenu* parent)
{
	GMenu* s = g_menu_new();
	g_menu_append_section(parent, NULL, G_MENU_MODEL(s));
	g_object_unref(s);
	return s;
}

static GMenu* submenu(GMenu* parent, int label)
{
	GMenu* s = g_menu_new();
	g_menu_append_submenu(parent, T(label), G_MENU_MODEL(s));
	g_object_unref(s);
	return s;
}

static void choice(GMenu* m, const char* label, const char* action, int value)
{
	GMenuItem* it = g_menu_item_new(label, NULL);
	g_menu_item_set_action_and_target_value(it, action, g_variant_new_int32(value));
	g_menu_append_item(m, it);
	g_object_unref(it);
}

static void buildFileMenu(GMenu* file)
{
	GMenu *s = menuSection(file), *recent;

	item(s, S_NEW, "win.new");
	item(s, S_OPEN, "win.open");
	recent = submenu(s, S_RECENT);
	{
		GMenu* top = menuSection(recent);
		if (!gSet.sampleHidden) item(top, S_SAMPLE_ITEM, "win.sample");
		for (guint i = 0; i < gSet.recent->len; i++)
		{
			GMenuItem* it = g_menu_item_new(NULL, NULL);
			char* label = g_strdup(gSet.recent->pdata[i]);
			const char* home = g_get_home_dir();
			GString* shown;
			if (g_str_has_prefix(label, home)) { char* t = g_strconcat("~", label + strlen(home), NULL); g_free(label); label = t; }
			shown = g_string_new(label);
			g_string_replace(shown, "_", "__", 0);   /* a single one marks an access key */
			g_menu_item_set_label(it, shown->str);
			g_string_free(shown, TRUE);
			g_menu_item_set_action_and_target_value(it, "win.open-recent", g_variant_new_string(gSet.recent->pdata[i]));
			g_menu_append_item(top, it);
			g_object_unref(it);
			g_free(label);
		}
		if (!gSet.recent->len) g_menu_append(top, T(S_RECENT_EMPTY), "win.none");
		item(menuSection(recent), S_RECENT_CLEAR, "win.clear-recent");
	}
	s = menuSection(file);
	item(s, S_OPEN_DIR, "win.open-folder");
	item(s, S_CLOSE_DIR, "win.close-folders");
	{
		GMenu* start = submenu(s, S_STARTUP_MENU);
		choice(start, T(S_STARTUP_RESTORE), "win.startup", START_RESTORE);
		choice(start, T(S_STARTUP_CLEAN), "win.startup", START_CLEAN);
		choice(start, T(S_STARTUP_PINNED), "win.startup", START_PINNED);
	}
	s = menuSection(file);
	item(s, S_SAVE, "win.save");
	item(s, S_SAVE_AS, "win.save-as");
	item(s, S_AUTO_SAVE, "win.autosave");
	s = menuSection(file);
	item(s, S_RESTORE_TABS, "win.restore-tabs");
	item(s, S_PREVIEW_TAB, "win.preview-tab");
	s = menuSection(file);
	item(s, S_EXPORT_HTML, "win.export");
	item(s, S_PRINT, "win.print");
	item(s, S_OPEN_FOLDER, "win.show-in-folder");
	s = menuSection(file);
	item(s, S_TAB_CLOSE, "win.close-tab");
	item(s, S_TAB_REOPEN, "win.reopen-tab");
	item(s, S_EXIT, "win.quit");
}

static void buildFormatMenu(GMenu* format)
{
	GMenu *s = menuSection(format), *h;
	static const char* const FMT[][2] = { { "bold", NULL }, { "italic", NULL }, { "strike", NULL }, { "code", NULL } };
	static const int FMT_LABEL[] = { S_BOLD, S_ITALIC, S_STRIKE, S_CODE };

	for (unsigned i = 0; i < G_N_ELEMENTS(FMT); i++)
	{
		GMenuItem* it = g_menu_item_new(T(FMT_LABEL[i]), NULL);
		g_menu_item_set_action_and_target_value(it, "win.format", g_variant_new_string(FMT[i][0]));
		g_menu_append_item(s, it);
		g_object_unref(it);
	}
	h = submenu(menuSection(format), S_HEADING);
	for (int lv = 1; lv <= 6; lv++)
	{
		char* label = g_strdup_printf("H%d", lv);
		choice(h, label, "win.heading", lv);
		g_free(label);
	}
	choice(menuSection(h), T(S_PARAGRAPH), "win.heading", 0);
	s = menuSection(format);
	{
		static const char* const BLOCK[] = { "blockQuote", "bulletList", "orderedList", "taskList", "codeBlock", "hr", "indent", "outdent" };
		static const int BLOCK_LABEL[] = { S_QUOTE, S_UL, S_OL, S_TASK, S_CODE_BLOCK, S_HR, S_INDENT, S_OUTDENT };
		for (unsigned i = 0; i < G_N_ELEMENTS(BLOCK); i++)
		{
			GMenuItem* it = g_menu_item_new(T(BLOCK_LABEL[i]), NULL);
			g_menu_item_set_action_and_target_value(it, "win.format", g_variant_new_string(BLOCK[i]));
			g_menu_append_item(s, it);
			g_object_unref(it);
		}
	}
	s = menuSection(format);
	choice(s, T(S_TABLE), "win.insert", 0);
	choice(s, T(S_LINK), "win.insert", 1);
	choice(s, T(S_IMAGE), "win.insert", 2);
}

static void buildViewMenu(GMenu* view)
{
	GMenu* s = menuSection(view);
	choice(s, T(S_MODE_VISUAL), "win.mode", MODE_VISUAL);
	choice(s, T(S_MODE_SOURCE), "win.mode", MODE_SOURCE);
	choice(s, T(S_MODE_PREVIEW), "win.mode", MODE_PREVIEW);
	s = menuSection(view);
	item(s, S_FILES, "win.files");
	item(s, S_OUTLINE, "win.outline");
	item(s, S_SEARCH_PANEL_MENU, "win.search");
	item(s, S_RECENT_PANEL_MENU, "win.recent-panel");
	{
		GMenu* l = submenu(s, S_LAYOUT);
		static const int NAMES[] = { S_LAYOUT_LEFT_ROWS, S_LAYOUT_LEFT_COLS, S_LAYOUT_SPLIT_FILES, S_LAYOUT_SPLIT_OUTLINE,
		                             S_LAYOUT_RIGHT_ROWS, S_LAYOUT_RIGHT_COLS };
		for (int i = 0; i < 6; i++) choice(l, T(NAMES[i]), "win.layout", i);
		item(menuSection(l), S_LAYOUT_PICKER, "win.layout-picker");
	}
	{
		GMenu* w = submenu(s, S_TEXT_WIDTH);
		static const int NAMES[] = { S_WIDTH_NORMAL, S_WIDTH_WIDE, S_WIDTH_WIDER, S_WIDTH_FULL };
		for (int i = 0; i < 4; i++) choice(w, T(NAMES[i]), "win.text-width", WIDTHS[i]);
	}
	s = menuSection(view);
	item(s, S_THEME_MENU, "win.theme");
	s = menuSection(view);
	item(s, S_ZOOM_IN, "win.zoom-in");
	item(s, S_ZOOM_OUT, "win.zoom-out");
	item(s, S_ZOOM_RESET, "win.zoom-reset");
	{
		GMenu* l = submenu(menuSection(view), S_LANGUAGE);
		choice(l, T(S_LANG_NAME_EN), "win.language", LANG_EN);
		choice(l, T(S_LANG_NAME_ES), "win.language", LANG_ES);
		choice(l, T(S_LANG_NAME_JA), "win.language", LANG_JA);
	}
}

GMenuModel* menuBarModel(void)
{
	return gtk_popover_menu_bar_get_menu_model(GTK_POPOVER_MENU_BAR(gMenuBar));
}

void rebuildMenu(void)
{
	GMenu* bar = g_menu_new();
	GMenu *file = submenu(bar, S_FILE), *edit = submenu(bar, S_EDIT), *format = submenu(bar, S_FORMAT);
	GMenu *view = submenu(bar, S_VIEW), *help = submenu(bar, S_HELP), *s;
	GAction* a;

	if (!gMenuBar) return;
	buildFileMenu(file);
	s = menuSection(edit);
	item(s, S_UNDO, "win.undo");
	item(s, S_REDO, "win.redo");
	s = menuSection(edit);
	item(s, S_FIND, "win.find");
	item(s, S_REPLACE, "win.replace");
	item(s, S_FIND_NEXT, "win.find-next");
	s = menuSection(edit);
	item(s, S_READ_ONLY, "win.read-only");
	item(s, S_SPELL, "win.spell");
	item(s, S_SPELL_LANGS, "win.spell-langs");
	buildFormatMenu(format);
	buildViewMenu(view);
	s = menuSection(help);
	item(s, S_MANUAL, "win.manual");
	item(s, S_GUIDE, "win.guide");
	item(s, S_SAMPLE, "win.sample");
	item(s, S_SAMPLE_IN_RECENT, "win.sample-in-recent");
	s = menuSection(help);
	item(s, S_CHECK_UPDATES, "win.check-updates");
	item(s, S_ABOUT, "win.about");
	gtk_popover_menu_bar_set_menu_model(GTK_POPOVER_MENU_BAR(gMenuBar), G_MENU_MODEL(bar));
	g_object_unref(bar);
	/* the states follow settings changed elsewhere (the toolbar, the layout window) */
	if ((a = g_action_map_lookup_action(G_ACTION_MAP(gWin), "layout"))) g_simple_action_set_state(G_SIMPLE_ACTION(a), g_variant_new_int32(layoutIndex()));
	if ((a = g_action_map_lookup_action(G_ACTION_MAP(gWin), "mode"))) g_simple_action_set_state(G_SIMPLE_ACTION(a), g_variant_new_int32(gSet.mode));
	if ((a = g_action_map_lookup_action(G_ACTION_MAP(gWin), "read-only"))) g_simple_action_set_state(G_SIMPLE_ACTION(a), g_variant_new_boolean(gSet.readOnly));
	if ((a = g_action_map_lookup_action(G_ACTION_MAP(gWin), "autosave"))) g_simple_action_set_state(G_SIMPLE_ACTION(a), g_variant_new_boolean(gSet.autoSave));
	if ((a = g_action_map_lookup_action(G_ACTION_MAP(gWin), "files"))) g_simple_action_set_state(G_SIMPLE_ACTION(a), g_variant_new_boolean(gSet.filesPanel));
	if ((a = g_action_map_lookup_action(G_ACTION_MAP(gWin), "outline"))) g_simple_action_set_state(G_SIMPLE_ACTION(a), g_variant_new_boolean(gSet.outline));
}

/* ------------------------------------------------------------------ toolbar */

static void onSeg(GtkToggleButton* b, gpointer d)
{
	if (gSyncing || !gtk_toggle_button_get_active(b)) return;
	g_action_change_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "mode"), g_variant_new_int32(GPOINTER_TO_INT(d)));
}

static void onLockSeg(GtkToggleButton* b, gpointer d)
{
	if (gSyncing || !gtk_toggle_button_get_active(b)) return;
	g_action_change_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "read-only"), g_variant_new_boolean(GPOINTER_TO_INT(d)));
}

static void onAutoBtn(GtkToggleButton* b, gpointer d)
{
	(void)d;
	if (gSyncing) return;
	g_action_change_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "autosave"), g_variant_new_boolean(gtk_toggle_button_get_active(b)));
}

static GtkWidget* toolButton(const char* markup, const char* icon, const char* action, GVariant* target, int tipText)
{
	GtkWidget* b = icon ? gtk_button_new_from_icon_name(icon) : gtk_button_new();
	if (markup)
	{
		GtkWidget* l = gtk_label_new(NULL);
		gtk_label_set_markup(GTK_LABEL(l), markup);
		gtk_button_set_child(GTK_BUTTON(b), l);
	}
	gtk_widget_add_css_class(b, "flat");
	gtk_actionable_set_action_name(GTK_ACTIONABLE(b), action);
	if (target) gtk_actionable_set_action_target_value(GTK_ACTIONABLE(b), target);
	g_object_set_data(G_OBJECT(b), "tip", GINT_TO_POINTER(tipText));
	return b;
}

static void sep(GtkWidget* box)
{
	GtkWidget* s = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
	gtk_widget_set_margin_start(s, 4);
	gtk_widget_set_margin_end(s, 4);
	gtk_box_append(GTK_BOX(box), s);
}

static void addFormat(GtkWidget* box, GtkWidget* b)
{
	gFormat[gFormatCount++] = b;
	gtk_box_append(GTK_BOX(box), b);
}

static GtkWidget* headingButton(void)
{
	GMenu* m = g_menu_new();
	GtkWidget* b = gtk_menu_button_new();
	for (int lv = 1; lv <= 6; lv++)
	{
		char* label = g_strdup_printf("H%d", lv);
		choice(m, label, "win.heading", lv);
		g_free(label);
	}
	choice(m, T(S_PARAGRAPH), "win.heading", 0);
	gtk_menu_button_set_label(GTK_MENU_BUTTON(b), "H");
	gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(b), G_MENU_MODEL(m));
	gtk_menu_button_set_has_frame(GTK_MENU_BUTTON(b), FALSE);
	g_object_set_data(G_OBJECT(b), "tip", GINT_TO_POINTER(S_HEADING));
	g_object_unref(m);
	return b;
}

static GtkWidget* segment(GtkWidget** buttons, int n, GCallback cb)
{
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class(box, "linked");
	gtk_widget_add_css_class(box, "segment");
	for (int i = 0; i < n; i++)
	{
		buttons[i] = gtk_toggle_button_new();
		if (i) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(buttons[i]), GTK_TOGGLE_BUTTON(buttons[0]));
		g_signal_connect(buttons[i], "toggled", cb, GINT_TO_POINTER(i));
		gtk_box_append(GTK_BOX(box), buttons[i]);
	}
	return box;
}

/* The toolbar: groups of buttons on the left, the view and edit switches on the right. When the
 * window is too narrow for all of it, the groups that do not fit (from the last one back) leave
 * the bar and a "⋯" button at their place offers their commands in a menu; the
 * switches on the right always stay. */
#define GROUPS 7
static GtkWidget* gGroups[GROUPS];
static GtkWidget *gMore, *gRightPart;
static int gFirstHidden = -1;           /* the first group in the ⋯ menu; -1 while all fit */

static int naturalWidth(GtkWidget* w)
{
	int min, nat;
	gtk_widget_measure(w, GTK_ORIENTATION_HORIZONTAL, -1, &min, &nat, NULL, NULL);
	return nat;
}

static void barMeasure(GtkWidget* bar, GtkOrientation o, int forSize, int* min, int* nat, int* minBase, int* natBase)
{
	(void)forSize;
	*min = *nat = 0;
	*minBase = *natBase = -1;
	for (GtkWidget* c = gtk_widget_get_first_child(bar); c; c = gtk_widget_get_next_sibling(c))
	{
		int cm, cn;
		if (!gtk_widget_should_layout(c)) continue;
		gtk_widget_measure(c, o, -1, &cm, &cn, NULL, NULL);
		if (o == GTK_ORIENTATION_VERTICAL) { *min = MAX(*min, cm); *nat = MAX(*nat, cn); }
		else if (c != gMore) *nat += cn;
	}
	/* the bar can shrink down to the switches and the ⋯ button */
	if (o == GTK_ORIENTATION_HORIZONTAL) *min = naturalWidth(gRightPart) + naturalWidth(gMore);
}

static void barAllocate(GtkWidget* bar, int width, int height, int baseline)
{
	int right = naturalWidth(gRightPart), more = naturalWidth(gMore), total = 0, x = 0, avail;
	gboolean all;

	(void)bar; (void)baseline;
	for (int i = 0; i < GROUPS; i++) total += naturalWidth(gGroups[i]);
	all = total + right <= width;
	avail = width - right - (all ? 0 : more);
	gFirstHidden = -1;
	for (int i = 0; i < GROUPS; i++)
	{
		int w = naturalWidth(gGroups[i]);
		gboolean fits = gFirstHidden < 0 && x + w <= avail;
		if (!fits && gFirstHidden < 0) gFirstHidden = i;
		gtk_widget_set_child_visible(gGroups[i], fits);
		if (fits) { gtk_widget_size_allocate(gGroups[i], &(GtkAllocation){ x, 0, w, height }, -1); x += w; }
	}
	gtk_widget_set_child_visible(gMore, !all);
	if (!all) gtk_widget_size_allocate(gMore, &(GtkAllocation){ x, 0, more, height }, -1);
	gtk_widget_size_allocate(gRightPart, &(GtkAllocation){ MAX(x, width - right), 0, right, height }, -1);
}

/* The ⋯ menu: the commands of the groups that left the bar, with the same actions, so they are
 * also reached from the keyboard and by screen readers. */
static void moreMenu(GtkMenuButton* b, gpointer d)
{
	GMenu* m = g_menu_new();
	(void)d;
	for (int i = gFirstHidden < 0 ? GROUPS : gFirstHidden; i < GROUPS; i++)
	{
		GMenu* s = menuSection(m);
		for (GtkWidget* c = gtk_widget_get_first_child(gGroups[i]); c; c = gtk_widget_get_next_sibling(c))
		{
			int label = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(c), "tip"));
			if (!label) continue;
			if (GTK_IS_MENU_BUTTON(c)) g_menu_append_submenu(s, T(label), gtk_menu_button_get_menu_model(GTK_MENU_BUTTON(c)));
			else
			{
				GMenuItem* it = g_menu_item_new(T(label), NULL);
				g_menu_item_set_action_and_target_value(it, gtk_actionable_get_action_name(GTK_ACTIONABLE(c)),
				                                        gtk_actionable_get_action_target_value(GTK_ACTIONABLE(c)));
				g_menu_append_item(s, it);
				g_object_unref(it);
			}
		}
	}
	gtk_menu_button_set_menu_model(b, G_MENU_MODEL(m));
	g_object_unref(m);
}

static GtkWidget* group(int i)
{
	GtkWidget* g = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 1);
	if (i) sep(g);
	gGroups[i] = g;
	return g;
}

static GtkWidget* buildToolbar(void)
{
	GtkWidget* bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget* g;

	gtk_widget_add_css_class(bar, "toolbar");
	gtk_widget_set_layout_manager(bar, gtk_custom_layout_new(NULL, barMeasure, barAllocate));
	g = group(0);
	gtk_box_append(GTK_BOX(g), toolButton(NULL, "document-new-symbolic", "files.new-file", NULL, S_NEW_MARKDOWN));
	gtk_box_append(GTK_BOX(g), toolButton(NULL, "folder-new-symbolic", "files.new-folder", NULL, S_NEW_FOLDER));
	g = group(1);
	addFormat(g, toolButton(NULL, "edit-undo-symbolic", "win.undo", NULL, S_UNDO));
	addFormat(g, toolButton(NULL, "edit-redo-symbolic", "win.redo", NULL, S_REDO));
	g = group(2);
	addFormat(g, headingButton());
	addFormat(g, toolButton("<b>B</b>", NULL, "win.format", g_variant_new_string("bold"), S_BOLD));
	addFormat(g, toolButton("<i>I</i>", NULL, "win.format", g_variant_new_string("italic"), S_ITALIC));
	addFormat(g, toolButton("<s>S</s>", NULL, "win.format", g_variant_new_string("strike"), S_STRIKE));
	addFormat(g, toolButton("❝", NULL, "win.format", g_variant_new_string("blockQuote"), S_QUOTE));
	addFormat(g, toolButton("―", NULL, "win.format", g_variant_new_string("hr"), S_HR));
	g = group(3);
	addFormat(g, toolButton("•≡", NULL, "win.format", g_variant_new_string("bulletList"), S_UL));
	addFormat(g, toolButton("1≡", NULL, "win.format", g_variant_new_string("orderedList"), S_OL));
	addFormat(g, toolButton("☑", NULL, "win.format", g_variant_new_string("taskList"), S_TASK));
	g = group(4);
	addFormat(g, toolButton(NULL, "format-indent-less-symbolic", "win.format", g_variant_new_string("outdent"), S_OUTDENT));
	addFormat(g, toolButton(NULL, "format-indent-more-symbolic", "win.format", g_variant_new_string("indent"), S_INDENT));
	g = group(5);
	addFormat(g, toolButton("▦", NULL, "win.insert", g_variant_new_int32(0), S_TABLE));
	addFormat(g, toolButton(NULL, "insert-image-symbolic", "win.insert", g_variant_new_int32(2), S_IMAGE));
	addFormat(g, toolButton(NULL, "insert-link-symbolic", "win.insert", g_variant_new_int32(1), S_LINK));
	g = group(6);
	addFormat(g, toolButton("<tt>&lt;/&gt;</tt>", NULL, "win.format", g_variant_new_string("code"), S_CODE));
	addFormat(g, toolButton("<tt>{ }</tt>", NULL, "win.format", g_variant_new_string("codeBlock"), S_CODE_BLOCK));
	for (int i = 0; i < GROUPS; i++) gtk_box_append(GTK_BOX(bar), gGroups[i]);

	gMore = gtk_menu_button_new();
	gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(gMore), "view-more-symbolic");
	gtk_menu_button_set_has_frame(GTK_MENU_BUTTON(gMore), FALSE);
	gtk_menu_button_set_create_popup_func(GTK_MENU_BUTTON(gMore), moreMenu, NULL, NULL);
	g_object_set_data(G_OBJECT(gMore), "tip", GINT_TO_POINTER(S_MORE_TOOLS));
	gtk_box_append(GTK_BOX(bar), gMore);

	gRightPart = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 1);
	sep(gRightPart);
	gtk_box_append(GTK_BOX(gRightPart), segment(gSeg, 3, G_CALLBACK(onSeg)));
	sep(gRightPart);
	gtk_box_append(GTK_BOX(gRightPart), segment(gLockSeg, 2, G_CALLBACK(onLockSeg)));
	sep(gRightPart);
	gAutoBtn = gtk_toggle_button_new();
	g_signal_connect(gAutoBtn, "toggled", G_CALLBACK(onAutoBtn), NULL);
	gtk_box_append(GTK_BOX(gRightPart), gAutoBtn);
	gtk_box_append(GTK_BOX(gRightPart), toolButton(NULL, "view-dual-symbolic", "win.layout-picker", NULL, S_LAYOUT_PICKER_TIP));
	gtk_box_append(GTK_BOX(bar), gRightPart);
	gToolbar = bar;
	return bar;
}

/* ------------------------------------------------------------------ status bar */

static void onZoomScale(GtkRange* r, gpointer d)
{
	(void)d;
	if (!gSyncing) setZoom(gtk_range_get_value(r) / 100.0);
}

static GtkWidget* buildStatusBar(void)
{
	GtkWidget* bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget* sp = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

	gtk_widget_add_css_class(bar, "statusbar");
	gStatus = gtk_label_new(NULL);
	gtk_label_set_ellipsize(GTK_LABEL(gStatus), PANGO_ELLIPSIZE_END);
	gWords = gtk_label_new(NULL);
	gtk_widget_set_hexpand(sp, TRUE);
	gtk_box_append(GTK_BOX(bar), gStatus);
	gtk_box_append(GTK_BOX(bar), sp);
	gtk_box_append(GTK_BOX(bar), gWords);
	gtk_box_append(GTK_BOX(bar), toolButton(NULL, "zoom-out-symbolic", "win.zoom-out", NULL, S_ZOOM_OUT));
	gZoomScale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 50, 300, 10);
	gtk_scale_set_draw_value(GTK_SCALE(gZoomScale), FALSE);
	gtk_widget_set_size_request(gZoomScale, 120, -1);
	g_signal_connect(gZoomScale, "value-changed", G_CALLBACK(onZoomScale), NULL);
	gtk_box_append(GTK_BOX(bar), gZoomScale);
	gtk_box_append(GTK_BOX(bar), toolButton(NULL, "zoom-in-symbolic", "win.zoom-in", NULL, S_ZOOM_IN));
	gZoomPct = toolButton(NULL, NULL, "win.zoom-reset", NULL, S_ZOOM_PCT_TIP);
	gtk_box_append(GTK_BOX(bar), gZoomPct);
	gStatusBar = bar;
	return bar;
}

/* Ctrl + mouse wheel zooms. */
static gboolean onScroll(GtkEventControllerScroll* c, double dx, double dy, gpointer d)
{
	(void)dx; (void)d;
	if (!(gtk_event_controller_get_current_event_state(GTK_EVENT_CONTROLLER(c)) & GDK_CONTROL_MASK) || dy == 0) return FALSE;
	setZoom(gSet.zoom + (dy < 0 ? 0.1 : -0.1));
	return TRUE;
}

/* ------------------------------------------------------------------ panes */

static GtkWidget* sideBox(GPtrArray* panes)
{
	GtkWidget* w = NULL;
	if (!panes->len) return NULL;
	w = panes->pdata[panes->len - 1];
	for (int i = (int)panes->len - 2; i >= 0; i--)
	{
		GtkWidget* p = gtk_paned_new(gSet.sideRows ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL);
		gtk_paned_set_start_child(GTK_PANED(p), panes->pdata[i]);
		gtk_paned_set_end_child(GTK_PANED(p), w);
		gtk_paned_set_shrink_start_child(GTK_PANED(p), FALSE);
		gtk_paned_set_shrink_end_child(GTK_PANED(p), FALSE);
		w = p;
	}
	return w;
}

static void detach(GtkWidget* w)
{
	GtkWidget* parent = gtk_widget_get_parent(w);
	if (!parent) return;
	if (GTK_IS_PANED(parent))
	{
		if (gtk_paned_get_start_child(GTK_PANED(parent)) == w) gtk_paned_set_start_child(GTK_PANED(parent), NULL);
		else gtk_paned_set_end_child(GTK_PANED(parent), NULL);
	}
	else gtk_box_remove(GTK_BOX(parent), w);
}

/* The Files, Contents and Search panes on their sides: one above the other or side by side. */
void arrangePanes(void)
{
	GPtrArray *left = g_ptr_array_new(), *right = g_ptr_array_new();
	GtkWidget *l, *r;

	gArranging = TRUE;
	detach(gFilesPane); detach(gOutlinePane); detach(gSearchPane);
	if (gSet.filesPanel) g_ptr_array_add(gSet.filesSide == SIDE_LEFT ? left : right, gFilesPane);
	if (gSet.outline) g_ptr_array_add(gSet.outlineSide == SIDE_LEFT ? left : right, gOutlinePane);
	if (gSet.searchPanel) g_ptr_array_add(gSet.filesSide == SIDE_LEFT ? left : right, gSearchPane);
	l = sideBox(left);
	r = sideBox(right);
	gtk_paned_set_start_child(GTK_PANED(gOuter), NULL);
	gtk_paned_set_end_child(GTK_PANED(gInner), NULL);
	if (l)
	{
		gtk_paned_set_start_child(GTK_PANED(gOuter), l);
		gLeftSides = gSet.sideRows || left->len == 1 ? 1 : 2;
		gtk_paned_set_position(GTK_PANED(gOuter), gSet.sideWidth * gLeftSides);
	}
	if (r)
	{
		gtk_paned_set_end_child(GTK_PANED(gInner), r);
		gRightWidth = gSet.sideWidth * (gSet.sideRows || right->len == 1 ? 1 : 2);
		gtk_paned_set_position(GTK_PANED(gInner), MAX(200, gtk_widget_get_width(gInner) - gRightWidth));
	}
	gLeft = l;
	gRight = r;
	gArranging = FALSE;
	g_ptr_array_free(left, TRUE);
	g_ptr_array_free(right, TRUE);
	rebuildMenu();
}

/* The divider of the left side was dragged: its width is kept (saved when the window closes). */
static void onOuterPos(GObject* o, GParamSpec* p, gpointer d)
{
	int at = gtk_paned_get_position(GTK_PANED(o));
	(void)p; (void)d;
	if (gLeft && !gArranging && at > 0) gSet.sideWidth = CLAMP(at / gLeftSides, 160, 900);
}

static int maxPosition(GObject* paned)
{
	int max = 0;
	g_object_get(paned, "max-position", &max, NULL);
	return max;
}

/* the right side keeps its width when the window changes size */
static void onInnerMax(GObject* o, GParamSpec* p, gpointer d)
{
	(void)p; (void)d;
	if (gRight) gtk_paned_set_position(GTK_PANED(o), MAX(200, maxPosition(o) - gRightWidth));
}

static void onInnerPos(GObject* o, GParamSpec* p, gpointer d)
{
	(void)p; (void)d;
	if (gRight && maxPosition(o) > 0) gRightWidth = maxPosition(o) - gtk_paned_get_position(GTK_PANED(o));
}

/* ------------------------------------------------------------------ texts */

/* The tooltip and the name for screen readers of every button of the toolbar, in its groups too. */
static void tipsIn(GtkWidget* w)
{
	for (GtkWidget* c = gtk_widget_get_first_child(w); c; c = gtk_widget_get_next_sibling(c))
	{
		if (g_object_get_data(G_OBJECT(c), "tip")) tipId(c, GPOINTER_TO_INT(g_object_get_data(G_OBJECT(c), "tip")));
		else if (GTK_IS_BOX(c)) tipsIn(c);
	}
}

void applyTexts(void)
{
	static const int SEG[] = { S_SEG_VISUAL, S_SEG_SOURCE, S_SEG_PREVIEW };
	static const int SEG_TIP[] = { S_TIP_VISUAL, S_TIP_SOURCE, S_TIP_PREVIEW };

	tipsIn(gToolbar);
	tipsIn(gStatusBar);
	for (int i = 0; i < 3; i++) { gtk_button_set_label(GTK_BUTTON(gSeg[i]), T(SEG[i])); gtk_widget_set_tooltip_text(gSeg[i], T(SEG_TIP[i])); }
	gtk_button_set_label(GTK_BUTTON(gLockSeg[0]), T(S_SEG_EDIT));
	gtk_widget_set_tooltip_text(gLockSeg[0], T(S_TIP_EDIT));
	gtk_button_set_label(GTK_BUTTON(gLockSeg[1]), T(S_SEG_READ));
	gtk_widget_set_tooltip_text(gLockSeg[1], T(S_TIP_READ));
	{
		char* t = menuText(S_AUTO_SAVE);
		gtk_button_set_label(GTK_BUTTON(gAutoBtn), t);
		g_free(t);
	}
	gtk_widget_set_tooltip_text(gAutoBtn, T(S_TIP_AUTO_SAVE));
	gtk_widget_set_tooltip_text(gZoomScale, T(S_ZOOM_SLIDER_TIP));
	gtk_entry_set_placeholder_text(GTK_ENTRY(gReplaceEntry), T(S_REPLACE_PLACEHOLDER));
	g_object_set(gFindEntry, "placeholder-text", T(S_FIND_PLACEHOLDER), NULL);
	gtk_check_button_set_label(GTK_CHECK_BUTTON(gFindCase), T(S_MATCH_CASE));
	gtk_button_set_label(GTK_BUTTON(gReplaceOne), T(S_REPLACE_ONE));
	gtk_button_set_label(GTK_BUTTON(gReplaceAll), T(S_REPLACE_ALL));
	rebuildMenu();
	filesApplyTexts();
	panesApplyTexts();
	refreshDocUi();
	showZoom();
}

/* ------------------------------------------------------------------ the window */

static void onSwitchPage(GtkNotebook* nb, GtkWidget* page, guint n, gpointer data)
{
	Doc* d = g_object_get_data(G_OBJECT(page), "doc");
	(void)nb; (void)n; (void)data;
	if (d && d != gCur)
	{
		gCur = d;
		docShow(d);
		if (gtk_widget_get_visible(gFindBar)) findRun(0);
	}
}

static void finishClose(gboolean closed, gpointer data)
{
	(void)data;
	if (!closed) return;                /* Cancel: the window stays */
	gCloseConfirmed = TRUE;
	gtk_window_close(gWin);
}

/* Size and maximised state are kept; every document with changes is saved or asked about first. */
static gboolean onCloseRequest(GtkWindow* w, gpointer d)
{
	(void)d;
	if (gCloseConfirmed || gNoSave) return FALSE;
	gSet.maximized = gtk_window_is_maximized(w);
	if (!gSet.maximized) gtk_window_get_default_size(w, &gSet.width, &gSet.height);
	saveSettings();
	docCloseAll(finishClose, NULL);
	return TRUE;
}

static gboolean onDrop(GtkDropTarget* t, const GValue* v, double x, double y, gpointer d)
{
	GSList* files = g_value_get_boxed(v);
	(void)t; (void)x; (void)y; (void)d;
	for (GSList* l = files; l; l = l->next)
	{
		char* p = g_file_get_path(l->data);
		if (p && g_file_test(p, G_FILE_TEST_IS_DIR)) filesAddFolder(p);
		else if (p) docOpen(p, FALSE);
		g_free(p);
	}
	return TRUE;
}

static void onThemeChanged(void)
{
	docsEach("mdApp.setTheme(theme)", jsArgs("s", "theme", gDark ? "dark" : "light"));
}

void buildWindow(void)
{
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget* center = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkEventController* scroll = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
	GtkDropTarget* drop = gtk_drop_target_new(GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);

	gWin = GTK_WINDOW(gtk_application_window_new(gApp));
	gtk_window_set_icon_name(gWin, APP_ID);
	gtk_widget_add_css_class(GTK_WIDGET(gWin), "vigia");
	gtk_window_set_default_size(gWin, gSet.width, gSet.height);
	if (gSet.maximized) gtk_window_maximize(gWin);
	addActions();
	addAccels();

	gMenuBar = gtk_popover_menu_bar_new_from_model(NULL);
	gtk_box_append(GTK_BOX(box), gMenuBar);
	gtk_box_append(GTK_BOX(box), buildToolbar());
	gFindBar = buildFindBar();
	gNotebook = gtk_notebook_new();
	gtk_notebook_set_scrollable(GTK_NOTEBOOK(gNotebook), TRUE);
	gtk_notebook_set_show_border(GTK_NOTEBOOK(gNotebook), FALSE);
	gtk_widget_set_vexpand(gNotebook, TRUE);
	gtk_widget_add_css_class(gNotebook, "editor-host");
	g_signal_connect(gNotebook, "switch-page", G_CALLBACK(onSwitchPage), NULL);
	{
		GtkWidget* plus = gtk_button_new_from_icon_name("list-add-symbolic");
		gtk_widget_add_css_class(plus, "flat");
		gtk_actionable_set_action_name(GTK_ACTIONABLE(plus), "win.new");
		g_object_set_data(G_OBJECT(plus), "tip", GINT_TO_POINTER(S_TAB_NEW));
		tipId(plus, S_TAB_NEW);
		gtk_notebook_set_action_widget(GTK_NOTEBOOK(gNotebook), plus, GTK_PACK_END);
	}
	gtk_box_append(GTK_BOX(center), gFindBar);
	gtk_box_append(GTK_BOX(center), gNotebook);

	gFilesPane = g_object_ref_sink(filesPane());
	gOutlinePane = g_object_ref_sink(outlinePane());
	gSearchPane = g_object_ref_sink(searchPane());
	gOuter = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gInner = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
	gtk_paned_set_end_child(GTK_PANED(gOuter), gInner);
	gtk_paned_set_start_child(GTK_PANED(gInner), center);
	gtk_paned_set_resize_start_child(GTK_PANED(gOuter), FALSE);
	gtk_paned_set_shrink_start_child(GTK_PANED(gOuter), FALSE);
	gtk_paned_set_resize_end_child(GTK_PANED(gInner), FALSE);
	gtk_paned_set_shrink_end_child(GTK_PANED(gInner), FALSE);
	g_signal_connect(gOuter, "notify::position", G_CALLBACK(onOuterPos), NULL);
	g_signal_connect(gInner, "notify::max-position", G_CALLBACK(onInnerMax), NULL);
	g_signal_connect(gInner, "notify::position", G_CALLBACK(onInnerPos), NULL);
	gtk_widget_set_vexpand(gOuter, TRUE);
	gtk_box_append(GTK_BOX(box), gOuter);
	gtk_box_append(GTK_BOX(box), buildStatusBar());
	gtk_window_set_child(gWin, box);

	g_signal_connect(scroll, "scroll", G_CALLBACK(onScroll), NULL);
	gtk_event_controller_set_propagation_phase(scroll, GTK_PHASE_CAPTURE);
	gtk_widget_add_controller(center, scroll);
	gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(drop), GTK_PHASE_CAPTURE);
	g_signal_connect(drop, "drop", G_CALLBACK(onDrop), NULL);
	gtk_widget_add_controller(GTK_WIDGET(gWin), GTK_EVENT_CONTROLLER(drop));
	g_signal_connect(gWin, "close-request", G_CALLBACK(onCloseRequest), NULL);
	themeChanged = onThemeChanged;

	arrangePanes();
	applyTexts();
	docStartup();
}
