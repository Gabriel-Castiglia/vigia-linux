/**
  settings.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The preferences, in ~/.config/vigia/settings.ini (a dedicated instance has its own file). A
  value that is missing or out of range takes its default, so an old or damaged file never stops
  Vigia; the lists (recent files, folders, favourites, tabs, spell check) are string lists. The
  previous save is kept in settings.ini.bak and read when the file itself cannot be.
**/

#include "vigia.h"

#define GROUP "settings"
#define MAX_RECENT 15

Settings gSet;
int gNoSave;

static char* iniFile(void)
{
	return g_build_filename(gConfigDir, "settings.ini", NULL);
}

static int keyInt(GKeyFile* k, const char* key, int def, int lo, int hi)
{
	GError* e = NULL;
	int v = g_key_file_get_integer(k, GROUP, key, &e);
	if (e) { g_error_free(e); return def; }
	return v < lo ? lo : v > hi ? hi : v;
}

static double keyDouble(GKeyFile* k, const char* key, double def, double lo, double hi)
{
	GError* e = NULL;
	double v = g_key_file_get_double(k, GROUP, key, &e);
	if (e) { g_error_free(e); return def; }
	return v < lo ? lo : v > hi ? hi : v;
}

static gint64 keyTime(GKeyFile* k, const char* key)
{
	GError* e = NULL;
	gint64 v = g_key_file_get_int64(k, GROUP, key, &e);
	if (e) { g_error_free(e); return 0; }
	return v;
}

/* ------------------------------------------------------------------ lists */

GPtrArray* listNew(void)
{
	return g_ptr_array_new_with_free_func(g_free);
}

gboolean listHas(GPtrArray* list, const char* s)
{
	for (guint i = 0; s && i < list->len; i++)
		if (!strcmp(list->pdata[i], s)) return TRUE;
	return FALSE;
}

gboolean listRemove(GPtrArray* list, const char* s)
{
	for (guint i = 0; s && i < list->len; i++)
		if (!strcmp(list->pdata[i], s)) { g_ptr_array_remove_index(list, i); return TRUE; }
	return FALSE;
}

/* First in the list, once; the list keeps at most "max" entries (0: no limit). */
void listToFront(GPtrArray* list, const char* s, guint max)
{
	char* copy = g_strdup(s);
	listRemove(list, copy);
	g_ptr_array_insert(list, 0, copy);
	while (max && list->len > max) g_ptr_array_remove_index(list, list->len - 1);
}

static GPtrArray* keyList(GKeyFile* k, const char* key, const char* const* def)
{
	GPtrArray* list = listNew();
	char** v = g_key_file_get_string_list(k, GROUP, key, NULL, NULL);
	const char* const* from = v ? (const char* const*)v : def;

	for (int i = 0; from && from[i]; i++)
		if (*from[i] && !listHas(list, from[i])) g_ptr_array_add(list, g_strdup(from[i]));
	g_strfreev(v);
	return list;
}

static void setList(GKeyFile* k, const char* key, GPtrArray* list)
{
	g_key_file_set_string_list(k, GROUP, key, (const char* const*)list->pdata, list->len);
}

/* ------------------------------------------------------------------ load and save */

/* FALSE for a file that is missing, damaged or cut short to nothing. */
static gboolean readIni(GKeyFile* k, const char* f)
{
	return g_key_file_load_from_file(k, f, G_KEY_FILE_NONE, NULL) && g_key_file_has_group(k, GROUP);
}

/* The desktop's language when it is Spanish or Japanese, English otherwise. */
static int systemLanguage(void)
{
	const char* const* names = g_get_language_names();
	for (int i = 0; names[i]; i++)
	{
		if (!strncmp(names[i], "ja", 2)) return LANG_JA;
		if (!strncmp(names[i], "es", 2)) return LANG_ES;
		if (!strncmp(names[i], "en", 2)) return LANG_EN;
	}
	return LANG_EN;
}

static void freeLists(void)
{
	GPtrArray** lists[] = { &gSet.recent, &gSet.folders, &gSet.pinned, &gSet.favorites, &gSet.openTabs,
	                        &gSet.spellLangs, &gSet.spellWords };
	for (unsigned i = 0; i < G_N_ELEMENTS(lists); i++)
		if (*lists[i]) { g_ptr_array_unref(*lists[i]); *lists[i] = NULL; }
}

void loadSettings(void)
{
	static const char* const SPELL[] = { "en", "es", "ja", NULL };
	GKeyFile* k = g_key_file_new();
	char* f = iniFile();
	char* bak = g_strconcat(f, ".bak", NULL);
	char* s;

	if (gNoSave || !readIni(k, f))
	{
		g_key_file_free(k);
		k = g_key_file_new();
		/* without the file (deleted to start again) the defaults; with one that cannot be read, its copy */
		if (!gNoSave && g_file_test(f, G_FILE_TEST_EXISTS) && !readIni(k, bak)) { g_key_file_free(k); k = g_key_file_new(); }
	}
	g_free(bak);
	freeLists();
	gSet.lang = keyInt(k, "Language", systemLanguage(), 0, LANG_COUNT - 1);
	gSet.theme = keyInt(k, "Theme", THEME_SYSTEM, THEME_SYSTEM, THEME_DARK);
	s = g_key_file_get_string(k, GROUP, "Colour", NULL);
	gSet.accent = s ? accentFromKey(s) : accentDefault();
	g_free(s);
	gSet.mode = keyInt(k, "Mode", MODE_VISUAL, MODE_VISUAL, MODE_PREVIEW);
	gSet.readOnly = keyInt(k, "ReadOnly", 0, 0, 1);
	gSet.autoSave = keyInt(k, "AutoSave", 1, 0, 1);
	gSet.spell = keyInt(k, "Spell", 1, 0, 1);
	gSet.restoreTabs = keyInt(k, "RestoreTabs", 0, 0, 1);
	gSet.previewTab = keyInt(k, "PreviewTab", 1, 0, 1);
	gSet.filesPanel = keyInt(k, "FilesPanel", 1, 0, 1);
	gSet.outline = keyInt(k, "Outline", 1, 0, 1);
	gSet.searchPanel = keyInt(k, "SearchPanel", 0, 0, 1);
	gSet.recentPanel = keyInt(k, "RecentPanel", 0, 0, 1);
	gSet.treeLocked = keyInt(k, "TreeLocked", 1, 0, 1);
	gSet.filesSide = keyInt(k, "FilesSide", SIDE_LEFT, SIDE_LEFT, SIDE_RIGHT);
	gSet.outlineSide = keyInt(k, "OutlineSide", SIDE_LEFT, SIDE_LEFT, SIDE_RIGHT);
	gSet.sideRows = keyInt(k, "SideRows", 1, 0, 1);
	gSet.sideWidth = keyInt(k, "SideWidth", 260, 160, 900);
	gSet.textWidth = keyInt(k, "TextWidth", 980, 0, 4000);
	gSet.zoom = keyDouble(k, "Zoom", 1.0, 0.5, 3.0);
	gSet.width = keyInt(k, "Width", 1200, 400, 20000);
	gSet.height = keyInt(k, "Height", 820, 300, 20000);
	gSet.maximized = keyInt(k, "Maximized", 0, 0, 1);
	gSet.startup = keyInt(k, "StartupFolders", START_RESTORE, START_RESTORE, START_PINNED);
	gSet.folderSort = keyInt(k, "FolderSort", SORT_OPENED, SORT_OPENED, SORT_MODIFIED);
	gSet.checkUpdates = keyInt(k, "CheckUpdates", 1, 0, 1);
	gSet.lastCheck = keyTime(k, "LastCheck");
	gSet.sampleShown = keyInt(k, "SampleShown", 0, 0, 1);
	gSet.sampleHidden = keyInt(k, "SampleHidden", 0, 0, 1);
	gSet.activeTab = keyInt(k, "ActiveTab", 0, 0, 10000);
	gSet.recent = keyList(k, "Recent", NULL);
	gSet.folders = keyList(k, "Folders", NULL);
	gSet.pinned = keyList(k, "PinnedFolders", NULL);
	gSet.favorites = keyList(k, "Favourites", NULL);
	gSet.openTabs = keyList(k, "OpenTabs", NULL);
	gSet.spellLangs = keyList(k, "SpellLanguages", SPELL);
	gSet.spellWords = keyList(k, "SpellWords", NULL);
	g_key_file_free(k);
	g_free(f);
}

/* g_key_file_save_to_file writes a temporary file and renames it over the old one, so a crash
 * never leaves half a settings file. A preference that cannot be saved never stops Vigia. */
void saveSettings(void)
{
	GKeyFile* k;
	char* f;

	if (gNoSave || g_mkdir_with_parents(gConfigDir, 0700) != 0) return;
	k = g_key_file_new();
	g_key_file_set_integer(k, GROUP, "Language", gSet.lang);
	g_key_file_set_integer(k, GROUP, "Theme", gSet.theme);
	g_key_file_set_string(k, GROUP, "Colour", ACCENTS[gSet.accent].key);
	g_key_file_set_integer(k, GROUP, "Mode", gSet.mode);
	g_key_file_set_integer(k, GROUP, "ReadOnly", gSet.readOnly);
	g_key_file_set_integer(k, GROUP, "AutoSave", gSet.autoSave);
	g_key_file_set_integer(k, GROUP, "Spell", gSet.spell);
	g_key_file_set_integer(k, GROUP, "RestoreTabs", gSet.restoreTabs);
	g_key_file_set_integer(k, GROUP, "PreviewTab", gSet.previewTab);
	g_key_file_set_integer(k, GROUP, "FilesPanel", gSet.filesPanel);
	g_key_file_set_integer(k, GROUP, "Outline", gSet.outline);
	g_key_file_set_integer(k, GROUP, "SearchPanel", gSet.searchPanel);
	g_key_file_set_integer(k, GROUP, "RecentPanel", gSet.recentPanel);
	g_key_file_set_integer(k, GROUP, "TreeLocked", gSet.treeLocked);
	g_key_file_set_integer(k, GROUP, "FilesSide", gSet.filesSide);
	g_key_file_set_integer(k, GROUP, "OutlineSide", gSet.outlineSide);
	g_key_file_set_integer(k, GROUP, "SideRows", gSet.sideRows);
	g_key_file_set_integer(k, GROUP, "SideWidth", gSet.sideWidth);
	g_key_file_set_integer(k, GROUP, "TextWidth", gSet.textWidth);
	g_key_file_set_double(k, GROUP, "Zoom", gSet.zoom);
	g_key_file_set_integer(k, GROUP, "Width", gSet.width);
	g_key_file_set_integer(k, GROUP, "Height", gSet.height);
	g_key_file_set_integer(k, GROUP, "Maximized", gSet.maximized);
	g_key_file_set_integer(k, GROUP, "StartupFolders", gSet.startup);
	g_key_file_set_integer(k, GROUP, "FolderSort", gSet.folderSort);
	g_key_file_set_integer(k, GROUP, "CheckUpdates", gSet.checkUpdates);
	g_key_file_set_int64(k, GROUP, "LastCheck", gSet.lastCheck);
	g_key_file_set_integer(k, GROUP, "SampleShown", gSet.sampleShown);
	g_key_file_set_integer(k, GROUP, "SampleHidden", gSet.sampleHidden);
	g_key_file_set_integer(k, GROUP, "ActiveTab", gSet.activeTab);
	setList(k, "Recent", gSet.recent);
	setList(k, "Folders", gSet.folders);
	setList(k, "PinnedFolders", gSet.pinned);
	setList(k, "Favourites", gSet.favorites);
	setList(k, "OpenTabs", gSet.openTabs);
	setList(k, "SpellLanguages", gSet.spellLangs);
	setList(k, "SpellWords", gSet.spellWords);
	f = iniFile();
	{
		GKeyFile* old = g_key_file_new();
		char* bak = g_strconcat(f, ".bak", NULL);
		if (readIni(old, f)) g_key_file_save_to_file(old, bak, NULL);   /* a damaged file never replaces a good copy */
		g_free(bak);
		g_key_file_free(old);
	}
	g_key_file_save_to_file(k, f, NULL);
	g_free(f);
	g_key_file_free(k);
}

/* File -> Open recent: at most MAX_RECENT files, the newest first. */
void addRecent(const char* path)
{
	listToFront(gSet.recent, path, MAX_RECENT);
	saveSettings();
}
