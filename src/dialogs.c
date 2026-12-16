/**
  dialogs.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The windows Vigia opens over the main one: About, Theme, Spell check, the layout of the panes,
  the questions for a table, a link or a picture, a name for a new or renamed item, and the
  question about a new version.
**/

#include "vigia.h"

#include <pango/pangocairo.h>
#include <sys/utsname.h>

static GtkWidget* dialog(const char* title, int width)
{
	GtkWidget* w = gtk_window_new();
	GtkEventController* esc = gtk_shortcut_controller_new();
	gtk_shortcut_controller_add_shortcut(GTK_SHORTCUT_CONTROLLER(esc),
		gtk_shortcut_new(gtk_keyval_trigger_new(GDK_KEY_Escape, 0), gtk_named_action_new("window.close")));
	gtk_widget_add_controller(w, esc);
	gtk_window_set_title(GTK_WINDOW(w), title);
	gtk_window_set_transient_for(GTK_WINDOW(w), gWin);
	gtk_window_set_modal(GTK_WINDOW(w), TRUE);
	gtk_window_set_resizable(GTK_WINDOW(w), FALSE);
	gtk_window_set_default_size(GTK_WINDOW(w), width, -1);
	gtk_widget_add_css_class(w, "vigia-dialog");
	gDialog = w;
	return w;
}

static void onDialogGone(GtkWidget* w, gpointer d)
{
	(void)d;
	if (gDialog == w) gDialog = NULL;
}

static GtkWidget* text(const char* t, const char* css)
{
	GtkWidget* l = gtk_label_new(t);
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_label_set_wrap(GTK_LABEL(l), TRUE);
	gtk_label_set_max_width_chars(GTK_LABEL(l), 60);
	if (css) gtk_widget_add_css_class(l, css);
	return l;
}

static GtkWidget* page(GtkWidget* w)
{
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_widget_set_margin_start(box, 24); gtk_widget_set_margin_end(box, 24);
	gtk_widget_set_margin_top(box, 20); gtk_widget_set_margin_bottom(box, 18);
	gtk_window_set_child(GTK_WINDOW(w), box);
	g_signal_connect(w, "destroy", G_CALLBACK(onDialogGone), NULL);
	return box;
}

static GtkWidget* buttonRow(void)
{
	GtkWidget* b = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	gtk_widget_set_halign(b, GTK_ALIGN_END);
	gtk_widget_set_margin_top(b, 12);
	return b;
}

static GtkWidget* closeButton(GtkWidget* w, int label)
{
	GtkWidget* b = gtk_button_new_with_label(T(label));
	gtk_widget_add_css_class(b, "accent-button");
	g_signal_connect_swapped(b, "clicked", G_CALLBACK(gtk_window_destroy), w);
	return b;
}

static GtkWidget* linkButton(const char* address)
{
	char* uri = g_str_has_prefix(address, "file://") ? g_strdup(address) : g_strconcat("https://", address, NULL);
	GtkWidget* b = gtk_link_button_new_with_label(uri, g_str_has_prefix(address, "file://") ? T(S_ABOUT_LICENSE_LINK) : address);
	gtk_widget_set_halign(b, GTK_ALIGN_START);
	g_free(uri);
	return b;
}

static GtkWidget* section(GtkWidget* box, const char* title)
{
	GtkWidget* l = text(title, "heading");
	gtk_widget_set_margin_top(l, 10);
	gtk_box_append(GTK_BOX(box), l);
	return l;
}

/* The spyglass in the chosen colour, with a title and a line under it. */
static GtkWidget* banner(const char* title, const char* line)
{
	GtkWidget* h = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
	GtkWidget* v = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	GdkTexture* t = iconTexture(gSet.accent, 128);
	GtkWidget* icon = gtk_image_new_from_paintable(GDK_PAINTABLE(t));

	g_object_unref(t);
	gtk_image_set_pixel_size(GTK_IMAGE(icon), 72);
	gtk_box_append(GTK_BOX(v), text(title, "app-title"));
	if (line) gtk_box_append(GTK_BOX(v), text(line, "hint"));
	gtk_widget_set_valign(v, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(h), icon);
	gtk_box_append(GTK_BOX(h), v);
	gtk_widget_set_margin_bottom(h, 8);
	return h;
}

/* ------------------------------------------------------------------ About */

static char* aboutInfo(void)
{
	struct utsname u;
	uname(&u);
	return g_strdup_printf("%s %s — © 2026 %s — GPL-2.0-only\nLinux %s %s · GTK %u.%u.%u · WebKitGTK %u.%u.%u",
	                       APP_NAME, VIGIA_VERSION_STR, APP_AUTHOR, u.release, u.machine,
	                       gtk_get_major_version(), gtk_get_minor_version(), gtk_get_micro_version(),
	                       webkit_get_major_version(), webkit_get_minor_version(), webkit_get_micro_version());
}

static void onCopyInfo(GtkButton* b, gpointer d)
{
	char* info = aboutInfo();
	(void)d;
	gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(b)), info);
	gtk_button_set_label(b, T(S_ABOUT_COPIED));
	g_free(info);
}

static void onCheckDaily(GtkCheckButton* b, gpointer d) { (void)d; gSet.checkUpdates = gtk_check_button_get_active(b); saveSettings(); }
static void onCheckNow(GtkButton* b, gpointer d)        { (void)b; (void)d; updateCheck(TRUE); }

void showAbout(void)
{
	char* title = menuText(S_ABOUT);
	GtkWidget* w = dialog(title, 540);
	GtkWidget* box = page(w);
	GtkWidget* row = buttonRow();
	GtkWidget *copy, *check, *now;
	char* version = TR(S_ABOUT_VERSION, VIGIA_VERSION_STR);
	char* credits = g_strdup_printf("TOAST UI Editor · ProseMirror · marked · github-markdown-css · Mermaid · KaTeX · gemoji — MIT\n"
	                                "highlight.js · jsdiff — BSD-3-Clause · DOMPurify — MPL-2.0\n"
	                                "GTK 4 · WebKitGTK · Enchant · libsoup · JSON-GLib · GnuTLS — LGPL · %s: hunspell (%s)\n%s",
	                                T(S_ABOUT_DICTS), T(S_ABOUT_SYSTEM), T(S_ABOUT_ICON));

	gtk_box_append(GTK_BOX(box), banner(APP_NAME, version));
	gtk_box_append(GTK_BOX(box), text(T(S_ABOUT_TAGLINE), NULL));
	section(box, T(S_ABOUT_BY));
	gtk_box_append(GTK_BOX(box), text("© 2026 " APP_AUTHOR, "hint"));
	gtk_box_append(GTK_BOX(box), text(T(S_ABOUT_LICENSE), NULL));
	gtk_box_append(GTK_BOX(box), linkButton("file:///usr/share/common-licenses/GPL-2"));
	gtk_box_append(GTK_BOX(box), linkButton(VIGIA_REPO_STR));
	gtk_box_append(GTK_BOX(box), text(T(S_WINDOWS_VERSION), "hint"));
	gtk_box_append(GTK_BOX(box), linkButton(WINDOWS_REPO));
	gtk_box_append(GTK_BOX(box), text(T(S_MAC_VERSION), "hint"));
	gtk_box_append(GTK_BOX(box), linkButton(MAC_REPO));
	section(box, T(S_ABOUT_CREDITS_TITLE));
	gtk_box_append(GTK_BOX(box), text(credits, "hint"));
	section(box, T(S_UPDATES_TITLE));
	check = gtk_check_button_new_with_label(T(S_CHECK_DAILY));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), gSet.checkUpdates);
	g_signal_connect(check, "toggled", G_CALLBACK(onCheckDaily), NULL);
	gtk_box_append(GTK_BOX(box), check);
	{
		char* t = menuText(S_CHECK_UPDATES);
		now = gtk_button_new_with_label(t);
		g_free(t);
	}
	gtk_widget_set_halign(now, GTK_ALIGN_START);
	g_signal_connect(now, "clicked", G_CALLBACK(onCheckNow), NULL);
	gtk_box_append(GTK_BOX(box), now);
	copy = gtk_button_new_with_label(T(S_ABOUT_COPY));
	g_signal_connect(copy, "clicked", G_CALLBACK(onCopyInfo), NULL);
	gtk_box_append(GTK_BOX(row), copy);
	gtk_box_append(GTK_BOX(row), closeButton(w, S_CLOSE));
	gtk_box_append(GTK_BOX(box), row);
	gtk_window_present(GTK_WINDOW(w));
	g_free(credits);
	g_free(version);
	g_free(title);
}

/* ------------------------------------------------------------------ Theme */

static GtkWidget* gSwatches[ACCENT_COUNT];

static void markSwatch(void)
{
	for (int i = 0; i < ACCENT_COUNT; i++)
		if (gSwatches[i])
		{
			if (i == gSet.accent) gtk_widget_add_css_class(gSwatches[i], "current");
			else gtk_widget_remove_css_class(gSwatches[i], "current");
		}
}

static void applyLook(void)
{
	saveSettings();
	refreshTheme();
	if (themeChanged) themeChanged();
	markSwatch();
}

static void onTheme(GtkCheckButton* b, gpointer d)
{
	if (!gtk_check_button_get_active(b)) return;
	gSet.theme = GPOINTER_TO_INT(d);
	applyLook();
}

static void onSwatch(GtkButton* b, gpointer d)
{
	(void)b;
	gSet.accent = GPOINTER_TO_INT(d);
	applyLook();
}

static void onThemeGone(GtkWidget* w, gpointer d)
{
	(void)w; (void)d;
	memset(gSwatches, 0, sizeof gSwatches);
}

void showTheme(void)
{
	char* title = menuText(S_THEME_MENU);
	GtkWidget* w = dialog(title, 440);
	GtkWidget* box = page(w);
	GtkWidget* grid = gtk_grid_new();
	GtkWidget* first = NULL;
	GtkWidget* row = buttonRow();
	const int THEMES[3][2] = { { THEME_LIGHT, S_THEME_LIGHT }, { THEME_DARK, S_THEME_DARK }, { THEME_SYSTEM, S_THEME_AUTO } };

	section(box, T(S_THEME_LOOK));
	for (int i = 0; i < 3; i++)
	{
		GtkWidget* r = gtk_check_button_new_with_label(T(THEMES[i][1]));
		if (first) gtk_check_button_set_group(GTK_CHECK_BUTTON(r), GTK_CHECK_BUTTON(first));
		else first = r;
		gtk_check_button_set_active(GTK_CHECK_BUTTON(r), gSet.theme == THEMES[i][0]);
		if (THEMES[i][0] == THEME_SYSTEM) gtk_widget_set_tooltip_text(r, T(S_THEME_AUTO_TIP));
		g_signal_connect(r, "toggled", G_CALLBACK(onTheme), GINT_TO_POINTER(THEMES[i][0]));
		gtk_box_append(GTK_BOX(box), r);
	}
	section(box, T(S_THEME_COLOR));
	gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	for (int i = 0; i < ACCENT_COUNT; i++)
	{
		GtkWidget* b = gtk_button_new();
		char* cls = g_strdup_printf("swatch-%d", i);
		gtk_widget_add_css_class(b, "swatch");
		gtk_widget_add_css_class(b, cls);
		gtk_widget_set_tooltip_text(b, T(ACCENTS[i].name));
		gtk_accessible_update_property(GTK_ACCESSIBLE(b), GTK_ACCESSIBLE_PROPERTY_LABEL, T(ACCENTS[i].name), -1);
		g_signal_connect(b, "clicked", G_CALLBACK(onSwatch), GINT_TO_POINTER(i));
		gtk_grid_attach(GTK_GRID(grid), b, i % 6, i / 6, 1, 1);
		gSwatches[i] = b;
		g_free(cls);
	}
	markSwatch();
	gtk_box_append(GTK_BOX(box), grid);
	gtk_box_append(GTK_BOX(box), text(T(S_THEME_NOTE), "hint"));
	gtk_box_append(GTK_BOX(row), closeButton(w, S_CLOSE));
	gtk_box_append(GTK_BOX(box), row);
	g_signal_connect(w, "destroy", G_CALLBACK(onThemeGone), NULL);
	gtk_window_present(GTK_WINDOW(w));
	g_free(title);
}

/* ------------------------------------------------------------------ Spell check */

static GtkWidget *gLangBox, *gWordBox;

static void fillSpell(void);

static void spellChanged(void)
{
	saveSettings();
	spellReload();
	docsEach("mdApp.spellReset()", NULL);
}

static void onSpellOn(GtkCheckButton* b, gpointer d)
{
	(void)d;
	g_action_change_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "spell"), g_variant_new_boolean(gtk_check_button_get_active(b)));
}

static void onLang(GtkCheckButton* b, gpointer d)
{
	const char* tag = g_object_get_data(G_OBJECT(b), "tag");
	(void)d;
	if (gtk_check_button_get_active(b)) { if (!listHas(gSet.spellLangs, tag)) g_ptr_array_add(gSet.spellLangs, g_strdup(tag)); }
	else listRemove(gSet.spellLangs, tag);
	spellChanged();
}

static void onRemoveWord(GtkButton* b, gpointer d)
{
	(void)d;
	listRemove(gSet.spellWords, g_object_get_data(G_OBJECT(b), "word"));
	spellChanged();
	fillSpell();
}

static void dictChosen(GObject* src, GAsyncResult* res, gpointer data)
{
	GFile* f = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
	GError* e = NULL;
	char* p = f ? g_file_get_path(f) : NULL;
	(void)data;
	if (p && !spellInstallDictionary(p, &e))
	{
		char* m = TR(S_SPELL_ADD_LANG_ERR, e ? e->message : p);
		showMessage(m);
		g_free(m);
	}
	else if (p) { docsEach("mdApp.spellReset()", NULL); if (gLangBox) fillSpell(); }
	if (e) g_error_free(e);
	g_free(p);
	if (f) g_object_unref(f);
}

static void onAddLang(GtkButton* b, gpointer d)
{
	static const char* const DIC[] = { ".dic", NULL };
	GtkFileDialog* fd = gtk_file_dialog_new();
	(void)b; (void)d;
	dialogFilter(fd, T(S_SPELL_ADD_LANG_FILTER), DIC);
	gtk_file_dialog_open(fd, gDialog ? GTK_WINDOW(gDialog) : gWin, NULL, dictChosen, NULL);
	g_object_unref(fd);
}

static void fillSpell(void)
{
	GtkWidget* c;
	GPtrArray* tags = spellDictionaries();

	while ((c = gtk_widget_get_first_child(gLangBox))) gtk_box_remove(GTK_BOX(gLangBox), c);
	while ((c = gtk_widget_get_first_child(gWordBox))) gtk_box_remove(GTK_BOX(gWordBox), c);
	g_ptr_array_add(tags, g_strdup("ja"));
	/* the languages chosen first, then the others, each part in the order of their tags */
	for (guint i = 0, chosen = 0; i < tags->len; i++)
		if (listHas(gSet.spellLangs, tags->pdata[i]))
		{
			gpointer t = g_ptr_array_steal_index(tags, i);
			g_ptr_array_insert(tags, chosen++, t);
		}
	for (guint i = 0; i < tags->len; i++)
	{
		char* name = spellLangName(tags->pdata[i]);
		GtkWidget* b = gtk_check_button_new_with_label(name);
		gtk_check_button_set_active(GTK_CHECK_BUTTON(b), listHas(gSet.spellLangs, tags->pdata[i]));
		g_object_set_data_full(G_OBJECT(b), "tag", g_strdup(tags->pdata[i]), g_free);
		g_signal_connect(b, "toggled", G_CALLBACK(onLang), NULL);
		gtk_box_append(GTK_BOX(gLangBox), b);
		g_free(name);
	}
	for (guint i = 0; i < gSet.spellWords->len; i++)
	{
		GtkWidget* line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		GtkWidget* l = gtk_label_new(gSet.spellWords->pdata[i]);
		char* rm = menuText(S_SPELL_REMOVE);
		GtkWidget* b = gtk_button_new_with_label(rm);
		gtk_label_set_xalign(GTK_LABEL(l), 0);
		gtk_widget_set_hexpand(l, TRUE);
		g_object_set_data_full(G_OBJECT(b), "word", g_strdup(gSet.spellWords->pdata[i]), g_free);
		g_signal_connect(b, "clicked", G_CALLBACK(onRemoveWord), NULL);
		gtk_box_append(GTK_BOX(line), l);
		gtk_box_append(GTK_BOX(line), b);
		gtk_box_append(GTK_BOX(gWordBox), line);
		g_free(rm);
	}
	g_ptr_array_unref(tags);
}

static void onSpellGone(GtkWidget* w, gpointer d)
{
	(void)w; (void)d;
	gLangBox = gWordBox = NULL;
}

void showSpellDialog(void)
{
	GtkWidget* w = dialog(T(S_SPELL_TITLE), 480);
	GtkWidget* box = page(w);
	GtkWidget* on = gtk_check_button_new_with_label(T(S_SPELL_ON));
	GtkWidget* scroll = gtk_scrolled_window_new();
	GtkWidget* add = gtk_button_new_with_label(T(S_SPELL_ADD_LANG));
	GtkWidget* row = buttonRow();

	gtk_check_button_set_active(GTK_CHECK_BUTTON(on), gSet.spell);
	g_signal_connect(on, "toggled", G_CALLBACK(onSpellOn), NULL);
	gtk_box_append(GTK_BOX(box), on);
	gtk_box_append(GTK_BOX(box), text(T(S_SPELL_LANGS_HINT), "hint"));
	gLangBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), gLangBox);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll), 160);
	gtk_box_append(GTK_BOX(box), scroll);
	gtk_widget_set_halign(add, GTK_ALIGN_START);
	g_signal_connect(add, "clicked", G_CALLBACK(onAddLang), NULL);
	gtk_box_append(GTK_BOX(box), add);
	gtk_box_append(GTK_BOX(box), text(T(S_SPELL_WORDS_HINT), "hint"));
	gWordBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_box_append(GTK_BOX(box), gWordBox);
	fillSpell();
	gtk_box_append(GTK_BOX(row), closeButton(w, S_CLOSE));
	gtk_box_append(GTK_BOX(box), row);
	g_signal_connect(w, "destroy", G_CALLBACK(onSpellGone), NULL);
	gtk_window_present(GTK_WINDOW(w));
}

/* ------------------------------------------------------------------ the layout of the panes */

/* A small drawing of one arrangement: the text in the middle, Files and Contents where that layout
 * puts them, each with the first letter of its title. */
static void drawLayout(GtkDrawingArea* a, cairo_t* cr, int w, int h, gpointer data)
{
	static const double BOX[6][2][4] = {
		{ { 0, 0, .25, .5 }, { 0, .5, .25, .5 } }, { { 0, 0, .18, 1 }, { .18, 0, .18, 1 } },
		{ { 0, 0, .25, 1 }, { .75, 0, .25, 1 } }, { { .75, 0, .25, 1 }, { 0, 0, .25, 1 } },
		{ { .75, 0, .25, .5 }, { .75, .5, .25, .5 } }, { { .64, 0, .18, 1 }, { .82, 0, .18, 1 } },
	};
	int i = GPOINTER_TO_INT(data);
	GdkRGBA fg;

	gtk_widget_get_color(GTK_WIDGET(a), &fg);
	cairo_set_line_width(cr, 1.5);
	cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 0.85);
	cairo_rectangle(cr, 1, 1, w - 2, h - 2);
	cairo_stroke(cr);
	for (int k = 0; k < 2; k++)
	{
		const double* b = BOX[i][k];
		cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, k ? 0.25 : 0.5);
		cairo_rectangle(cr, 1 + b[0] * (w - 2) + 1, 1 + b[1] * (h - 2) + 1, b[2] * (w - 2) - 2, b[3] * (h - 2) - 2);
		cairo_fill(cr);
		{
			char first[8] = { 0 };          /* one character takes 4 bytes at most */
			PangoLayout* l;
			g_utf8_strncpy(first, T(k ? S_OUTLINE_TITLE : S_FILES_TITLE), 1);
			l = gtk_widget_create_pango_layout(GTK_WIDGET(a), first);
			cairo_set_source_rgba(cr, fg.red, fg.green, fg.blue, 1);
			cairo_move_to(cr, 1 + b[0] * (w - 2) + 5, 1 + b[1] * (h - 2) + 2);
			pango_cairo_show_layout(cr, l);
			g_object_unref(l);
		}
	}
}

static void onLayout(GtkButton* b, gpointer d)
{
	GtkWidget* w = GTK_WIDGET(gtk_widget_get_root(GTK_WIDGET(b)));
	g_action_change_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "layout"), g_variant_new_int32(GPOINTER_TO_INT(d)));
	gtk_window_destroy(GTK_WINDOW(w));
}

void showLayoutDialog(void)
{
	static const int NAMES[] = { S_LAYOUT_LEFT_ROWS, S_LAYOUT_LEFT_COLS, S_LAYOUT_SPLIT_FILES, S_LAYOUT_SPLIT_OUTLINE,
	                             S_LAYOUT_RIGHT_ROWS, S_LAYOUT_RIGHT_COLS };
	GtkWidget* w = dialog(T(S_LAYOUT_PICKER_TITLE), 520);
	GtkWidget* box = page(w);
	GtkWidget* grid = gtk_grid_new();
	GtkWidget* row = buttonRow();
	GVariant* cur = g_action_get_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "layout"));

	gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
	for (int i = 0; i < 6; i++)
	{
		GtkWidget* b = gtk_button_new();
		GtkWidget* v = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
		GtkWidget* pic = gtk_drawing_area_new();
		char* name = menuText(NAMES[i]);
		GtkWidget* l = gtk_label_new(name);
		gtk_label_set_wrap(GTK_LABEL(l), TRUE);
		gtk_label_set_max_width_chars(GTK_LABEL(l), 18);
		gtk_label_set_justify(GTK_LABEL(l), GTK_JUSTIFY_CENTER);
		gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(pic), 120);
		gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(pic), 70);
		gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(pic), drawLayout, GINT_TO_POINTER(i), NULL);
		gtk_box_append(GTK_BOX(v), pic);
		gtk_box_append(GTK_BOX(v), l);
		gtk_button_set_child(GTK_BUTTON(b), v);
		gtk_widget_add_css_class(b, "layout");
		if (cur && g_variant_get_int32(cur) == i) gtk_widget_add_css_class(b, "current");
		g_signal_connect(b, "clicked", G_CALLBACK(onLayout), GINT_TO_POINTER(i));
		gtk_grid_attach(GTK_GRID(grid), b, i % 3, i / 3, 1, 1);
		g_free(name);
	}
	if (cur) g_variant_unref(cur);
	gtk_box_append(GTK_BOX(box), grid);
	gtk_box_append(GTK_BOX(row), closeButton(w, S_CLOSE));
	gtk_box_append(GTK_BOX(box), row);
	gtk_window_present(GTK_WINDOW(w));
}

/* ------------------------------------------------------------------ questions with fields */

typedef struct { GtkWidget* win; GtkWidget* f[2]; int kind; void (*named)(const char*, gpointer); gpointer data; gboolean done; } Fields;

static void fieldsOk(GtkWidget* w, gpointer d)
{
	Fields* f = d;
	const char* a = gtk_editable_get_text(GTK_EDITABLE(f->f[0]));
	const char* b = f->f[1] ? gtk_editable_get_text(GTK_EDITABLE(f->f[1])) : "";

	(void)w;
	f->done = TRUE;
	if (f->named) f->named(*a ? a : NULL, f->data);
	else if (f->kind == 0)
	{
		int cols = CLAMP(atoi(a), 1, 20), rows = CLAMP(atoi(b), 1, 100);
		editorExec("addTable", g_variant_new_parsed("{'columnCount': <%i>, 'rowCount': <%i>}", cols, rows + 1));
	}
	else if (f->kind == 1 && *b) editorExec("addLink", g_variant_new_parsed("{'linkUrl': <%s>, 'linkText': <%s>}", b, *a ? a : b));
	else if (f->kind == 2 && *a) editorExec("addImage", g_variant_new_parsed("{'imageUrl': <%s>, 'altText': <%s>}", a, b));
	gtk_window_destroy(GTK_WINDOW(f->win));
}

static void fieldsGone(GtkWidget* w, gpointer d)
{
	Fields* f = d;
	(void)w;
	if (!f->done && f->named) f->named(NULL, f->data);
	g_free(f);
}

/* A picture or a linked file picked on disk: relative to the document when it is beside or below
 * it, with spaces escaped. */
static void browsed(GObject* src, GAsyncResult* res, gpointer data)
{
	Fields* f = data;
	GFile* file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(src), res, NULL);
	char* p = file ? g_file_get_path(file) : NULL;

	if (p)
	{
		char* dir = gCur && gCur->path ? g_path_get_dirname(gCur->path) : NULL;
		const char* use = dir && pathInside(p, dir) ? p + strlen(dir) + !g_str_has_suffix(dir, "/") : p;
		GString* s = g_string_new(use);
		g_string_replace(s, " ", "%20", 0);
		gtk_editable_set_text(GTK_EDITABLE(f->f[f->kind == 2 ? 0 : 1]), s->str);
		if (f->kind == 2 && !*gtk_editable_get_text(GTK_EDITABLE(f->f[1])))
		{
			char* base = stemOf(p);
			gtk_editable_set_text(GTK_EDITABLE(f->f[1]), base);
			g_free(base);
		}
		g_string_free(s, TRUE);
		g_free(dir);
	}
	g_free(p);
	if (file) g_object_unref(file);
}

static void onBrowse(GtkButton* b, gpointer d)
{
	Fields* f = d;
	GtkFileDialog* fd = gtk_file_dialog_new();
	(void)b;
	if (f->kind == 2)
	{
		GtkFileFilter* ff = gtk_file_filter_new();
		GListStore* filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
		gtk_file_filter_set_name(ff, T(S_IMG_FILTER));
		gtk_file_filter_add_pixbuf_formats(ff);
		gtk_file_filter_add_suffix(ff, "svg");
		gtk_file_filter_add_suffix(ff, "webp");
		g_list_store_append(filters, ff);
		gtk_file_dialog_set_filters(fd, G_LIST_MODEL(filters));
		g_object_unref(filters);
		g_object_unref(ff);
	}
	gtk_file_dialog_open(fd, GTK_WINDOW(f->win), NULL, browsed, f);
	g_object_unref(fd);
}

static GtkWidget* field(GtkWidget* grid, int row, const char* label, const char* value)
{
	GtkWidget* l = gtk_label_new(label);
	GtkWidget* e = gtk_entry_new();
	gtk_label_set_xalign(GTK_LABEL(l), 0);
	gtk_editable_set_text(GTK_EDITABLE(e), value ? value : "");
	gtk_widget_set_hexpand(e, TRUE);
	gtk_entry_set_activates_default(GTK_ENTRY(e), TRUE);
	gtk_grid_attach(GTK_GRID(grid), l, 0, row, 1, 1);
	gtk_grid_attach(GTK_GRID(grid), e, 1, row, 1, 1);
	return e;
}

static Fields* fieldsDialog(const char* title, int kind)
{
	Fields* f = g_new0(Fields, 1);
	GtkWidget* box;
	GtkWidget* grid = gtk_grid_new();
	GtkWidget* row = buttonRow();
	GtkWidget *cancel, *ok;

	f->kind = kind;
	f->win = dialog(title, 440);
	box = page(f->win);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	gtk_box_append(GTK_BOX(box), grid);
	cancel = gtk_button_new_with_label(T(S_CANCEL));
	g_signal_connect_swapped(cancel, "clicked", G_CALLBACK(gtk_window_destroy), f->win);
	ok = gtk_button_new_with_label("OK");
	gtk_widget_add_css_class(ok, "accent-button");
	g_signal_connect(ok, "clicked", G_CALLBACK(fieldsOk), f);
	gtk_window_set_default_widget(GTK_WINDOW(f->win), ok);
	gtk_box_append(GTK_BOX(row), cancel);
	gtk_box_append(GTK_BOX(row), ok);
	gtk_box_append(GTK_BOX(box), row);
	g_signal_connect(f->win, "destroy", G_CALLBACK(fieldsGone), f);
	g_object_set_data(G_OBJECT(f->win), "grid", grid);
	return f;
}

void askInsert(int kind)
{
	static const int TITLES[] = { S_TABLE, S_LINK, S_IMAGE };
	char* title;
	Fields* f;
	GtkWidget* grid;

	if (!gCur || !gCur->ready || gSet.mode == MODE_PREVIEW || gSet.readOnly) return;
	title = menuText(TITLES[kind]);
	f = fieldsDialog(title, kind);
	grid = g_object_get_data(G_OBJECT(f->win), "grid");
	if (kind == 0) { f->f[0] = field(grid, 0, T(S_COLUMNS), "3"); f->f[1] = field(grid, 1, T(S_ROWS), "3"); }
	else if (kind == 1) { f->f[0] = field(grid, 0, T(S_LINK_TEXT), NULL); f->f[1] = field(grid, 1, T(S_LINK_URL), NULL); }
	else { f->f[0] = field(grid, 0, T(S_IMAGE_URL), NULL); f->f[1] = field(grid, 1, T(S_IMAGE_ALT), NULL); }
	if (kind)
	{
		GtkWidget* b = gtk_button_new_with_label(T(S_BROWSE));
		g_signal_connect(b, "clicked", G_CALLBACK(onBrowse), f);
		gtk_grid_attach(GTK_GRID(grid), b, 2, kind == 2 ? 0 : 1, 1, 1);
	}
	gtk_window_present(GTK_WINDOW(f->win));
	g_free(title);
}

void askName(const char* title, const char* initial, void (*done)(const char* name, gpointer), gpointer data)
{
	Fields* f = fieldsDialog(title, -1);
	GtkWidget* grid = g_object_get_data(G_OBJECT(f->win), "grid");
	const char* dot;

	f->named = done;
	f->data = data;
	f->f[0] = field(grid, 0, "", initial);
	gtk_window_present(GTK_WINDOW(f->win));
	/* the name selected without its extension, ready to be typed over */
	dot = strrchr(initial, '.');
	gtk_editable_select_region(GTK_EDITABLE(f->f[0]), 0, dot && dot != initial ? (int)g_utf8_pointer_to_offset(initial, dot) : -1);
}

/* ------------------------------------------------------------------ a new version */

typedef struct { void (*answer)(int, gpointer); gpointer data; gboolean answered; } NewVersion;

static void onChoice(GtkButton* b, gpointer d)
{
	NewVersion* nv = d;
	GtkWidget* w = GTK_WIDGET(gtk_widget_get_root(GTK_WIDGET(b)));
	nv->answered = TRUE;
	nv->answer(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b), "choice")), nv->data);
	gtk_window_destroy(GTK_WINDOW(w));
}

static void onNewVersionGone(GtkWidget* w, gpointer d)
{
	NewVersion* nv = d;
	(void)w;
	if (!nv->answered) nv->answer(0, nv->data);   /* closed: the same as Later */
	g_free(nv);
}

/* Asked once: 0 Later, 1 What's new (the release page), 2 Update now (only when the release
 * carries a signed package for this computer). */
void showNewVersion(const char* version, gboolean installable, void (*answer)(int, gpointer), gpointer data)
{
	GtkWidget* w = dialog(APP_NAME, 460);
	GtkWidget* box = page(w);
	GtkWidget* buttons = buttonRow();
	NewVersion* nv = g_new0(NewVersion, 1);
	char* body = TR(installable ? S_UPDATE_ASK : S_UPDATE_AVAILABLE, version, VIGIA_VERSION_STR);
	const int LABELS[3] = { S_UPDATE_LATER, S_UPDATE_NOTES, S_UPDATE_NOW };

	nv->answer = answer;
	nv->data = data;
	gtk_box_append(GTK_BOX(box), banner(APP_NAME, NULL));
	gtk_box_append(GTK_BOX(box), text(body, NULL));
	for (int i = 0; i < (installable ? 3 : 2); i++)
	{
		GtkWidget* b = gtk_button_new_with_label(T(LABELS[i]));
		g_object_set_data(G_OBJECT(b), "choice", GINT_TO_POINTER(i));
		if (i == (installable ? 2 : 1)) gtk_widget_add_css_class(b, "accent-button");
		g_signal_connect(b, "clicked", G_CALLBACK(onChoice), nv);
		gtk_box_append(GTK_BOX(buttons), b);
	}
	gtk_box_append(GTK_BOX(box), buttons);
	g_signal_connect(w, "destroy", G_CALLBACK(onNewVersionGone), nv);
	gtk_window_present(GTK_WINDOW(w));
	g_free(body);
}
