/**
  panel.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The Files pane: the open folders as a tree of their Markdown files, with the favourites (a star
  on any file or folder) and, optionally, the recent files above it. A click opens a file in a
  passing tab; the right click has the file commands. Creating, renaming and deleting need the tree
  unlocked (the padlock); a deleted item goes to the desktop's Trash, and where
  there is none (some network folders and removable drives) the question says it is for good. Its
  tabs close without saving, and it leaves the favourites and the recent files. The open folders
  themselves are closed from their menu, not renamed or deleted from here. Each listed folder
  is watched, so the tree follows what other programs do on disk.
**/

#include "vigia.h"

#include <errno.h>
#include <glib/gstdio.h>

#define RECENT_SHOWN 8

static GtkWidget *gTitle, *gFavTitle, *gRecentTitle, *gFavList, *gRecentList, *gHint, *gOpenBtn, *gTreeView;
static GtkWidget *gLockBtn, *gRefreshBtn, *gSortBtn, *gAddBtn;
static GPtrArray* gStars;                /* the star buttons of the tree's rows, which GTK reuses */
static GListStore* gRoots;
static GtkTreeListModel* gTree;
static GtkSingleSelection* gSel;
static GSimpleActionGroup* gActions;
static gboolean gNoAskDelete;

static void refreshLists(void);

/* ------------------------------------------------------------------ what is on disk */

/* What was last found at a listed path: the favourites, the recent files, the open folders and the
 * rows under them. The window never waits for a disk that does not answer (a network folder that went
 * away): each path is asked in the background, one task each so a dead server does not hold up the
 * rest, and the pane is made again when an answer changes. The rows under an open folder are told
 * by its listing. */
enum { SEEN_THERE = 1, SEEN_DIR = 2 };
static GHashTable* gSeen;                /* path -> SEEN_* + 1 */
static GHashTable* gAsking;              /* the paths being asked */
static guint gSeenRedo;

static int look(const char* path)
{
	return g_file_test(path, G_FILE_TEST_IS_DIR) ? SEEN_THERE | SEEN_DIR : g_file_test(path, G_FILE_TEST_EXISTS) ? SEEN_THERE : 0;
}

static void lookThread(GTask* t, gpointer src, gpointer path, GCancellable* c)
{
	(void)src; (void)c;
	g_task_return_int(t, look(path));
}

static gboolean seenRedo(gpointer d)
{
	(void)d;
	gSeenRedo = 0;
	filesRefresh();
	return G_SOURCE_REMOVE;
}

static void looked(GObject* src, GAsyncResult* res, gpointer d)
{
	const char* path = g_task_get_task_data(G_TASK(res));
	int now = (int)g_task_propagate_int(G_TASK(res), NULL);
	gpointer was = g_hash_table_lookup(gSeen, path);

	(void)src; (void)d;
	if (GPOINTER_TO_INT(was) != now + 1)
	{
		g_hash_table_insert(gSeen, g_strdup(path), GINT_TO_POINTER(now + 1));
		if (!gSeenRedo) gSeenRedo = g_idle_add(seenRedo, NULL);   /* once for a burst of answers */
	}
	g_hash_table_remove(gAsking, path);
}

static void askSeen(const char* path)
{
	GTask* t;
	if (g_hash_table_contains(gAsking, path)) return;
	g_hash_table_add(gAsking, g_strdup(path));
	t = g_task_new(NULL, NULL, looked, NULL);
	g_task_set_task_data(t, g_strdup(path), g_free);
	g_task_run_in_thread(t, lookThread);
	g_object_unref(t);
}

/* SEEN_* as last found, or -1 before the first answer (asked now). */
static int seen(const char* path)
{
	gpointer v = g_hash_table_lookup(gSeen, path);
	if (!v) askSeen(path);
	return GPOINTER_TO_INT(v) - 1;
}

/* A folder as last found; before the first answer, the guess. */
static gboolean seenDir(const char* path, gboolean guess)
{
	int at = seen(path);
	return at < 0 ? guess : (at & SEEN_DIR) != 0;
}

static void askAll(GPtrArray* paths)
{
	for (guint i = 0; i < paths->len; i++) askSeen(paths->pdata[i]);
}

/* Every few seconds: has a listed path gone or come back? */
static gboolean seenAgain(gpointer d)
{
	(void)d;
	askAll(gSet.folders);
	askAll(gSet.favorites);
	if (gSet.recentPanel) askAll(gSet.recent);
	return G_SOURCE_CONTINUE;
}

/* ------------------------------------------------------------------ the tree's model */

static int byName(gconstpointer a, gconstpointer b)
{
	const char *x = *(const char* const*)a, *y = *(const char* const*)b;
	char* bx = g_path_get_basename(x);
	char* by = g_path_get_basename(y);
	char* kx = g_utf8_collate_key_for_filename(bx, -1);
	char* ky = g_utf8_collate_key_for_filename(by, -1);
	int r = strcmp(kx, ky);
	g_free(bx); g_free(by); g_free(kx); g_free(ky);
	return gSet.folderSort == SORT_ZA ? -r : r;
}

static gint64 mtime(const char* path)
{
	GStatBuf st;
	return g_stat(path, &st) == 0 ? (gint64)st.st_mtime : 0;
}

static int byTime(gconstpointer a, gconstpointer b)
{
	gint64 x = mtime(*(const char* const*)a), y = mtime(*(const char* const*)b);
	return x < y ? 1 : x > y ? -1 : byName(a, b);
}

/* A folder's entries: its folders first, then its Markdown files, hidden ones left out. */
static GPtrArray* entries(const char* dir)
{
	GPtrArray *dirs = listNew(), *files = listNew();
	GDir* d = g_dir_open(dir, 0, NULL);
	const char* name;

	while (d && (name = g_dir_read_name(d)))
	{
		char* full;
		int at;
		if (name[0] == '.') continue;
		full = g_build_filename(dir, name, NULL);
		at = look(full);
		if (!(at & SEEN_DIR) && !isMarkdown(full)) { g_free(full); continue; }
		g_hash_table_insert(gSeen, g_strdup(full), GINT_TO_POINTER(at + 1));   /* its row asks nothing */
		g_ptr_array_add(at & SEEN_DIR ? dirs : files, full);
	}
	if (d) g_dir_close(d);
	g_ptr_array_sort(dirs, gSet.folderSort == SORT_MODIFIED ? byTime : byName);
	g_ptr_array_sort(files, gSet.folderSort == SORT_MODIFIED ? byTime : byName);
	for (guint i = 0; i < files->len; i++) g_ptr_array_add(dirs, g_strdup(files->pdata[i]));
	g_ptr_array_unref(files);
	return dirs;
}

static const char* itemPath(gpointer item)
{
	return gtk_string_object_get_string(GTK_STRING_OBJECT(item));
}

/* The listed folder changed on disk: entries that went away are removed and new ones inserted
 * in place, so the folders opened under it stay open. */
static void syncList(GtkStringList* list, const char* dir)
{
	GPtrArray* now = entries(dir);
	guint n = g_list_model_get_n_items(G_LIST_MODEL(list));

	for (int i = (int)n - 1; i >= 0; i--)
		if (!listHas(now, gtk_string_list_get_string(list, i))) gtk_string_list_remove(list, i);
	for (guint k = 0; k < now->len; k++)
	{
		const char* have = k < g_list_model_get_n_items(G_LIST_MODEL(list)) ? gtk_string_list_get_string(list, k) : NULL;
		if (!have || strcmp(have, now->pdata[k]))
		{
			const char* add[] = { now->pdata[k], NULL };
			guint at = k;
			for (guint j = k + 1; have && j < g_list_model_get_n_items(G_LIST_MODEL(list)); j++)
				if (!strcmp(gtk_string_list_get_string(list, j), now->pdata[k])) { gtk_string_list_remove(list, j); break; }
			gtk_string_list_splice(list, at, 0, add);
		}
	}
	g_ptr_array_unref(now);
}

static void onDirChanged(GFileMonitor* m, GFile* f, GFile* o, GFileMonitorEvent ev, gpointer data)
{
	GtkStringList* list = data;
	(void)f; (void)o;
	if (ev == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT || ev == G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED) return;
	syncList(list, g_object_get_data(G_OBJECT(m), "dir"));
	wikiForget();
}

static GListModel* childModel(gpointer item, gpointer data)
{
	const char* path = itemPath(item);
	GtkStringList* list;
	GPtrArray* e;
	GFile* f;
	GFileMonitor* m;

	(void)data;
	if (!seenDir(path, FALSE)) return NULL;   /* an open folder unfolds once it has answered */
	list = gtk_string_list_new(NULL);
	e = entries(path);
	for (guint i = 0; i < e->len; i++) gtk_string_list_append(list, e->pdata[i]);
	g_ptr_array_unref(e);
	f = g_file_new_for_path(path);
	if ((m = g_file_monitor_directory(f, G_FILE_MONITOR_WATCH_MOVES, NULL, NULL)))
	{
		g_object_set_data_full(G_OBJECT(m), "dir", g_strdup(path), g_free);
		g_signal_connect(m, "changed", G_CALLBACK(onDirChanged), list);
		g_object_set_data_full(G_OBJECT(list), "monitor", m, g_object_unref);
	}
	g_object_unref(f);
	return G_LIST_MODEL(list);
}

static GPtrArray* sortedRoots(void)
{
	GPtrArray* r = listNew();
	for (guint i = 0; i < gSet.folders->len; i++) g_ptr_array_add(r, g_strdup(gSet.folders->pdata[i]));
	if (gSet.folderSort != SORT_OPENED) g_ptr_array_sort(r, gSet.folderSort == SORT_MODIFIED ? byTime : byName);
	/* the pinned folders always come first */
	for (int i = (int)r->len - 1, top = 0; i >= top; i--)
		if (listHas(gSet.pinned, r->pdata[i])) { g_ptr_array_insert(r, 0, g_ptr_array_steal_index(r, i)); top++; i++; }
	return r;
}

static GtkTreeListRow* rowAt(guint i)
{
	return g_list_model_get_item(G_LIST_MODEL(gTree), i);
}

/* The row holds its item, so the text lives as long as the row. */
static const char* rowPath(GtkTreeListRow* row)
{
	gpointer item = gtk_tree_list_row_get_item(row);
	const char* path = itemPath(item);
	g_object_unref(item);
	return path;
}

static char* selectedPath(void);

/* The tree made again from the open folders; the ones that were unfolded, and the selected row,
 * stay as they were. */
void filesRefresh(void)
{
	GPtrArray* r = sortedRoots();
	GHashTable* open = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	char* selected = selectedPath();

	for (guint i = 0; i < g_list_model_get_n_items(G_LIST_MODEL(gTree)); i++)
	{
		GtkTreeListRow* row = rowAt(i);
		if (gtk_tree_list_row_get_expanded(row)) g_hash_table_add(open, g_strdup(rowPath(row)));
		g_object_unref(row);
	}
	g_list_store_remove_all(gRoots);
	for (guint i = 0; i < r->len; i++)
	{
		GtkStringObject* o = gtk_string_object_new(r->pdata[i]);
		g_list_store_append(gRoots, o);
		g_object_unref(o);
	}
	/* unfolding a row puts its own right after it, so they are reached by this same loop */
	for (guint i = 0; i < g_list_model_get_n_items(G_LIST_MODEL(gTree)); i++)
	{
		GtkTreeListRow* row = rowAt(i);
		if (g_hash_table_contains(open, rowPath(row))) gtk_tree_list_row_set_expanded(row, TRUE);
		if (selected && !strcmp(selected, rowPath(row))) gtk_single_selection_set_selected(gSel, i);
		g_object_unref(row);
	}
	g_hash_table_destroy(open);
	g_free(selected);
	gtk_widget_set_visible(gHint, r->len == 0);
	gtk_widget_set_visible(gOpenBtn, r->len == 0);
	g_ptr_array_unref(r);
	refreshLists();
	wikiForget();
}

void filesAddFolder(const char* path)
{
	char* full = g_canonicalize_filename(path, NULL);
	if (!listHas(gSet.folders, full)) g_ptr_array_add(gSet.folders, g_strdup(full));
	if (!gSet.filesPanel)
	{
		GAction* a = g_action_map_lookup_action(G_ACTION_MAP(gWin), "files");
		g_action_change_state(a, g_variant_new_boolean(TRUE));
	}
	saveSettings();
	filesRefresh();
	g_free(full);
}

/* At start: the folders of the last session, none, or only the pinned ones. */
void filesStartup(void)
{
	if (gSet.startup == START_CLEAN) g_ptr_array_set_size(gSet.folders, 0);
	else if (gSet.startup == START_PINNED)
	{
		g_ptr_array_set_size(gSet.folders, 0);
		for (guint i = 0; i < gSet.pinned->len; i++) g_ptr_array_add(gSet.folders, g_strdup(gSet.pinned->pdata[i]));
	}
	saveSettings();
	filesRefresh();
}

static void folderChosen(GObject* src, GAsyncResult* res, gpointer data)
{
	GFile* f = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(src), res, NULL);
	(void)data;
	if (f)
	{
		char* p = g_file_get_path(f);
		if (p) filesAddFolder(p);
		g_free(p);
		g_object_unref(f);
	}
}

void pickFolder(void)
{
	GtkFileDialog* fd = gtk_file_dialog_new();
	gtk_file_dialog_select_folder(fd, gWin, NULL, folderChosen, NULL);
	g_object_unref(fd);
}

/* ------------------------------------------------------------------ the selected item */

static char* selectedPath(void)
{
	GtkTreeListRow* row = gtk_single_selection_get_selected_item(gSel);
	return row ? g_strdup(rowPath(row)) : NULL;
}

/* Where a new file or folder goes from the toolbar: the selected folder, the folder of the selected
 * file, or Documents/Vigia with nothing selected (made once the name is given). */
static char* targetFolder(void)
{
	char* p = selectedPath();
	char* dir;

	if (p && g_file_test(p, G_FILE_TEST_IS_DIR)) return p;
	if (p) { dir = g_path_get_dirname(p); g_free(p); return dir; }
	dir = g_build_filename(g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS) ? g_get_user_special_dir(G_USER_DIRECTORY_DOCUMENTS)
	                       : g_get_home_dir(), "Vigia", NULL);
	return dir;
}

void filesCurrentChanged(void)
{
	guint n = g_list_model_get_n_items(G_LIST_MODEL(gTree));
	if (!gCur || !gCur->path) return;
	for (guint i = 0; i < n; i++)
	{
		GtkTreeListRow* row = rowAt(i);
		gboolean hit = !strcmp(rowPath(row), gCur->path);
		g_object_unref(row);
		if (hit) { gtk_single_selection_set_selected(gSel, i); return; }
	}
}

/* ------------------------------------------------------------------ file commands */

static gboolean needsUnlock(void)
{
	if (gSet.treeLocked) { flash(T(S_NEEDS_UNLOCK)); return TRUE; }
	return FALSE;
}

/* Renamed or moved on disk: the open documents, the folders and the favourites follow. */
static void followMove(const char* from, const char* to)
{
	GPtrArray* lists[] = { gSet.folders, gSet.pinned, gSet.favorites, gSet.recent };
	docMoved(from, to);
	for (unsigned l = 0; l < G_N_ELEMENTS(lists); l++)
		for (guint i = 0; i < lists[l]->len; i++)
			if (pathInside(lists[l]->pdata[i], from))
			{
				char* now = g_strconcat(to, (char*)lists[l]->pdata[i] + strlen(from), NULL);
				g_free(lists[l]->pdata[i]);
				lists[l]->pdata[i] = now;
			}
	saveSettings();
	filesRefresh();
	rebuildMenu();                      /* Open recent shows the new path */
}

/* The open folders themselves are not renamed or deleted from the tree. */
static gboolean canEdit(const char* path)
{
	return !listHas(gSet.folders, path);
}

static gboolean validName(const char* name)
{
	return name && *name && !strchr(name, '/') && strcmp(name, ".") && strcmp(name, "..");
}

/* A new document starts with its name as a heading. */
static gboolean newFile(const char* path)
{
	char* stem = stemOf(path);
	char* text = g_strdup_printf("# %s\n", stem);
	gboolean ok = g_file_set_contents(path, text, -1, NULL);
	g_free(text);
	g_free(stem);
	return ok;
}

typedef struct { char* dir; gboolean folder; } NewItem;

static void newNamed(const char* name, gpointer data)
{
	NewItem* ni = data;
	char *file = NULL, *full;

	if (name)
	{
		if (!validName(name)) { char* m = TR(S_NAME_INVALID, name); showMessage(m); g_free(m); goto out; }
		file = !ni->folder && !isMarkdown(name) ? g_strconcat(name, ".md", NULL) : g_strdup(name);
		full = g_build_filename(ni->dir, file, NULL);
		g_mkdir_with_parents(ni->dir, 0755);
		if (g_file_test(full, G_FILE_TEST_EXISTS)) { char* m = TR(S_NAME_EXISTS, file); showMessage(m); g_free(m); }
		else if (ni->folder ? g_mkdir(full, 0755) != 0 : !newFile(full))
		{
			char* m = TR(S_NEW_ITEM_FAILED, g_strerror(errno));
			showMessage(m);
			g_free(m);
		}
		else
		{
			gboolean inPanel = FALSE;
			for (guint i = 0; i < gSet.folders->len; i++) inPanel |= pathInside(full, gSet.folders->pdata[i]);
			if (!inPanel) filesAddFolder(ni->dir);
			if (!ni->folder) docOpen(full, FALSE);
		}
		g_free(full);
	}
out:
	g_free(file);
	g_free(ni->dir);
	g_free(ni);
}

/* dir: the folder of a menu of the tree; NULL: the selection decides. */
static void newItem(gboolean folder, const char* dir)
{
	NewItem* ni;
	char *title, *base;

	if (needsUnlock()) return;
	ni = g_new0(NewItem, 1);
	ni->dir = dir ? g_strdup(dir) : targetFolder();
	ni->folder = folder;
	title = TR(S_NEW_ITEM_NAME, ni->dir);
	base = uniqueName(ni->dir, T(folder ? S_NEW_FOLDER_DEFAULT : S_NEW_MARKDOWN_DEFAULT), folder ? "" : ".md");
	{
		char* shown = g_path_get_basename(base);
		askName(title, shown, newNamed, ni);
		g_free(shown);
	}
	g_free(base);
	g_free(title);
}

static void renamed(const char* name, gpointer data)
{
	char* from = data;
	char* dir = g_path_get_dirname(from);
	char* to = name ? g_build_filename(dir, name, NULL) : NULL;

	if (!name) ;
	else if (!validName(name)) { char* m = TR(S_NAME_INVALID, name); showMessage(m); g_free(m); }
	else if (strcmp(from, to) && g_file_test(to, G_FILE_TEST_EXISTS)) { char* m = TR(S_NAME_EXISTS, name); showMessage(m); g_free(m); }
	else if (strcmp(from, to) && g_rename(from, to) != 0) { char* m = TR(S_MOVE_FAILED, g_strerror(errno)); showMessage(m); g_free(m); }
	else if (strcmp(from, to)) followMove(from, to);
	g_free(to);
	g_free(dir);
	g_free(from);
}

/* Deleted: its tabs close without saving (a save would bring it back), and it leaves Favourites
 * and Open recent together with everything that was inside it. */
static void followDelete(const char* path)
{
	GPtrArray* lists[] = { gSet.favorites, gSet.recent };
	docDeleted(path);
	for (unsigned l = 0; l < G_N_ELEMENTS(lists); l++)
		for (guint i = lists[l]->len; i-- > 0;)
			if (pathInside(lists[l]->pdata[i], path)) g_ptr_array_remove_index(lists[l], i);
	saveSettings();
	rebuildMenu();
	refreshLists();
}

static void deleteDone(const char* path, GError* e, gboolean forGood)
{
	char* name = g_path_get_basename(path);
	char* m;
	if (e) { m = TR(S_DELETE_FAILED, name, e->message); showMessage(m); }
	else { followDelete(path); m = TR(forGood ? S_DELETED_FOR_GOOD : S_DELETED, name); flash(m); }
	g_free(m);
	g_free(name);
}

/* Without asking again: where there is no Trash, once the question was answered, and in the
 * self-test, so its files never reach the user's Trash. */
void filesDeleteForGood(const char* path)
{
	GError* e = NULL;
	deleteTree(path, &e);
	deleteDone(path, e, TRUE);
	if (e) g_error_free(e);
}

static void onForGood(int choice, gpointer data)
{
	if (choice == 1) filesDeleteForGood(data);
	g_free(data);
}

static void trashNow(char* path)
{
	GFile* f = g_file_new_for_path(path);
	GError* e = NULL;

	if (g_file_trash(f, NULL, &e)) deleteDone(path, NULL, FALSE);
	else if (g_error_matches(e, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED))
	{
		/* no Trash here: always asked, and the question says it is for good */
		char* name = g_path_get_basename(path);
		char* text = TR(g_file_test(path, G_FILE_TEST_IS_DIR) ? S_DELETE_ASK_FOLDER_FOR_GOOD : S_DELETE_ASK_FILE_FOR_GOOD, name);
		const char* buttons[] = { T(S_CANCEL), T(S_DELETE_BTN), NULL };
		ask(APP_NAME, text, buttons, 0, onForGood, g_strdup(path));
		g_free(text);
		g_free(name);
	}
	else deleteDone(path, e, FALSE);
	if (e) g_error_free(e);
	g_object_unref(f);
	g_free(path);
}

static void onDeleteAnswer(int choice, gpointer data)
{
	if (choice == 2) gNoAskDelete = TRUE;
	if (choice >= 1) trashNow(data);
	else g_free(data);
}

static void deleteItem(const char* path)
{
	char *name, *text;
	const char* buttons[] = { T(S_CANCEL), T(S_DELETE_BTN), T(S_DELETE_NO_ASK), NULL };

	if (!canEdit(path) || needsUnlock()) return;
	if (gNoAskDelete) { trashNow(g_strdup(path)); return; }
	name = g_path_get_basename(path);
	text = TR(g_file_test(path, G_FILE_TEST_IS_DIR) ? S_DELETE_ASK_FOLDER : S_DELETE_ASK_FILE, name);
	ask(APP_NAME, text, buttons, 0, onDeleteAnswer, g_strdup(path));
	g_free(text);
	g_free(name);
}

static void renameItem(const char* path)
{
	char* base;
	if (!canEdit(path) || needsUnlock()) return;
	base = g_path_get_basename(path);
	askName(T(S_RENAME_NAME), base, renamed, g_strdup(path));
	g_free(base);
}

static void toggleFavourite(const char* path)
{
	char* name = g_path_get_basename(path);
	char* m;
	if (listRemove(gSet.favorites, path)) m = TR(S_FAV_REMOVED, name);
	else { g_ptr_array_add(gSet.favorites, g_strdup(path)); m = TR(S_FAV_ADDED, name); }
	flash(m);
	saveSettings();
	refreshLists();
	g_free(m);
	g_free(name);
}

static void moveIn(GPtrArray* list, const char* path, int step)
{
	for (guint i = 0; i < list->len; i++)
		if (!strcmp(list->pdata[i], path))
		{
			int j = (int)i + step;
			if (j < 0 || j >= (int)list->len) return;
			gpointer t = list->pdata[i];
			list->pdata[i] = list->pdata[j];
			list->pdata[j] = t;
			return;
		}
}

/* The profile of a folder: named after it. Two folders with the same name do not share an instance:
 * the profile notes whose it is (target.txt), and another path adds a short code made from the
 * path. A profile without that note is taken by the first one that opens it. */
static char* dedicatedName(const char* path)
{
	char* name = g_path_get_basename(path);
	char* key = profileKey(name);
	char* dir = g_build_filename(g_get_user_config_dir(), "vigia", "profiles", key, NULL);
	char* note = g_build_filename(dir, "target.txt", NULL);
	char* whose = NULL;

	if (!g_file_get_contents(note, &whose, NULL, NULL))
	{
		if (g_mkdir_with_parents(dir, 0700) == 0) g_file_set_contents(note, path, -1, NULL);
	}
	else if (strcmp(whose, path))
	{
		char* code = g_compute_checksum_for_string(G_CHECKSUM_SHA256, path, -1);
		char* own = g_strdup_printf("%s-%.6s", name, code);
		g_free(code);
		g_free(name);
		name = own;
	}
	g_free(whose); g_free(note); g_free(dir); g_free(key);
	return name;
}

/* One argument of a launcher's Exec line: in double quotes, with ", `, $ and \ behind a backslash
 * (written twice: the file has its own escapes) and % doubled, as a single one starts a code. */
static char* execArg(const char* s)
{
	GString* o = g_string_new("\"");
	for (; *s; s++)
	{
		if (strchr("\"`$\\", *s)) g_string_append(o, "\\\\");
		if (*s == '\\' || *s == '%') g_string_append_c(o, *s);
		g_string_append_c(o, *s);
	}
	g_string_append_c(o, '"');
	return g_string_free(o, FALSE);
}

/* A dedicated instance: a Vigia of its own for one folder. */
static void dedicated(const char* path, gboolean shortcut)
{
	char* name = dedicatedName(path);
	char* exe = g_file_read_link("/proc/self/exe", NULL);

	if (!shortcut)
	{
		const char* argv[] = { exe ? exe : "vigia", "--profile", name, path, NULL };
		g_spawn_async(NULL, (char**)argv, NULL, G_SPAWN_DEFAULT, NULL, NULL, NULL, NULL);
	}
	else
	{
		const char* desk = g_get_user_special_dir(G_USER_DIRECTORY_DESKTOP);
		char* file = g_strdup_printf("%s/vigia-%s.desktop", desk ? desk : g_get_home_dir(), name);
		char* qpath = execArg(path);
		char* qname = execArg(name);
		char* body = g_strdup_printf("[Desktop Entry]\nType=Application\nName=%s — %s\nExec=vigia --profile %s %s\nIcon=%s\nTerminal=false\n",
		                             APP_NAME, name, qname, qpath, APP_ID);
		char* m;
		if (g_file_set_contents(file, body, -1, NULL) && g_chmod(file, 0755) == 0)
		{
			/* Nemo and Nautilus run a launcher on the desktop only once it is marked as trusted */
			GFile* f = g_file_new_for_path(file);
			g_file_set_attribute_string(f, "metadata::trusted", "true", G_FILE_QUERY_INFO_NONE, NULL, NULL);
			g_object_unref(f);
			m = TR(S_DEDICATED_DONE, file);
			flash(m);
		}
		else { m = g_strdup(T(S_DEDICATED_FAIL)); showMessage(m); }
		g_free(m); g_free(body); g_free(qname); g_free(qpath); g_free(file);
	}
	g_free(exe);
	g_free(name);
}

static void onClearFavourites(int choice, gpointer data)
{
	(void)data;
	if (choice != 1) return;
	g_ptr_array_set_size(gSet.favorites, 0);
	saveSettings();
	refreshLists();
}

static void onFileAction(GSimpleAction* a, GVariant* p, gpointer data)
{
	const char* name = g_action_get_name(G_ACTION(a));
	const char* path = p ? g_variant_get_string(p, NULL) : NULL;
	(void)data;

	if (!strcmp(name, "new-file") || !strcmp(name, "new-file-in")) newItem(FALSE, path);
	else if (!strcmp(name, "new-folder") || !strcmp(name, "new-folder-in")) newItem(TRUE, path);
	else if (!strcmp(name, "open")) { if (g_file_test(path, G_FILE_TEST_IS_DIR)) launchFile(path); else docOpen(path, FALSE); }
	else if (!strcmp(name, "copy-path")) gdk_clipboard_set_text(gtk_widget_get_clipboard(GTK_WIDGET(gWin)), path);
	else if (!strcmp(name, "show")) showInFolder(path);
	else if (!strcmp(name, "rename")) renameItem(path);
	else if (!strcmp(name, "delete")) deleteItem(path);
	else if (!strcmp(name, "txt")) convertToTxt(path);
	else if (!strcmp(name, "favourite")) toggleFavourite(path);
	else if (!strcmp(name, "pin"))
	{
		if (!listRemove(gSet.pinned, path)) g_ptr_array_add(gSet.pinned, g_strdup(path));
		saveSettings();
		filesRefresh();
	}
	else if (!strcmp(name, "close-folder")) { listRemove(gSet.folders, path); saveSettings(); filesRefresh(); }
	else if (!strcmp(name, "folder-up") || !strcmp(name, "folder-down"))
	{
		moveIn(gSet.folders, path, name[7] == 'u' ? -1 : 1);
		saveSettings();
		filesRefresh();
	}
	else if (!strcmp(name, "fav-up") || !strcmp(name, "fav-down"))
	{
		moveIn(gSet.favorites, path, name[4] == 'u' ? -1 : 1);
		saveSettings();
		refreshLists();
	}
	else if (!strcmp(name, "dedicated")) dedicated(path, FALSE);
	else if (!strcmp(name, "shortcut")) dedicated(path, TRUE);
	else if (!strcmp(name, "fav-sort")) { g_ptr_array_sort(gSet.favorites, byName); saveSettings(); refreshLists(); }
	else if (!strcmp(name, "fav-missing"))
	{
		for (int i = (int)gSet.favorites->len - 1; i >= 0; i--)
			if (seen(gSet.favorites->pdata[i]) == 0) g_ptr_array_remove_index(gSet.favorites, i);   /* as the menu found them */
		saveSettings();
		refreshLists();
	}
	else if (!strcmp(name, "fav-clear"))
	{
		const char* buttons[] = { T(S_CANCEL), T(S_FAV_CLEAR_BTN), NULL };
		ask(APP_NAME, T(S_FAV_CLEAR_ASK), buttons, 0, onClearFavourites, NULL);
	}
	else if (!strcmp(name, "hide-recent"))
		g_action_change_state(g_action_map_lookup_action(G_ACTION_MAP(gWin), "recent-panel"), g_variant_new_boolean(FALSE));
	else if (!strcmp(name, "refresh")) filesRefresh();
	else if (!strcmp(name, "add-folder")) pickFolder();
}

static void onSortChoice(GSimpleAction* a, GVariant* v, gpointer data)
{
	(void)data;
	g_simple_action_set_state(a, v);
	gSet.folderSort = g_variant_get_int32(v);
	saveSettings();
	filesRefresh();
}

static void addFileActions(void)
{
	static const char* const WITH_PATH[] = {
		"open", "copy-path", "show", "rename", "delete", "txt", "favourite", "pin", "close-folder", "folder-up",
		"folder-down", "fav-up", "fav-down", "dedicated", "shortcut", "new-file-in", "new-folder-in",
	};
	static const char* const PLAIN[] = { "new-file", "new-folder", "fav-sort", "fav-missing", "fav-clear", "hide-recent", "refresh", "add-folder" };
	GSimpleAction* sort;

	gActions = g_simple_action_group_new();
	for (unsigned i = 0; i < G_N_ELEMENTS(WITH_PATH) + G_N_ELEMENTS(PLAIN); i++)
	{
		gboolean wp = i < G_N_ELEMENTS(WITH_PATH);
		GSimpleAction* a = g_simple_action_new(wp ? WITH_PATH[i] : PLAIN[i - G_N_ELEMENTS(WITH_PATH)], wp ? G_VARIANT_TYPE_STRING : NULL);
		g_signal_connect(a, "activate", G_CALLBACK(onFileAction), NULL);
		g_action_map_add_action(G_ACTION_MAP(gActions), G_ACTION(a));
		g_object_unref(a);
	}
	sort = g_simple_action_new_stateful("sort", G_VARIANT_TYPE_INT32, g_variant_new_int32(gSet.folderSort));
	g_signal_connect(sort, "change-state", G_CALLBACK(onSortChoice), NULL);
	g_action_map_add_action(G_ACTION_MAP(gActions), G_ACTION(sort));
	g_object_unref(sort);
}

static void syncLock(void)
{
	static const char* const EDITS[] = { "new-file", "new-folder", "new-file-in", "new-folder-in", "rename", "delete" };
	gtk_button_set_icon_name(GTK_BUTTON(gLockBtn), gSet.treeLocked ? "changes-prevent-symbolic" : "changes-allow-symbolic");
	gtk_widget_set_tooltip_text(gLockBtn, T(gSet.treeLocked ? S_TREE_LOCKED_TIP : S_TREE_UNLOCKED_TIP));
	for (unsigned i = 0; i < G_N_ELEMENTS(EDITS); i++)
		g_simple_action_set_enabled(G_SIMPLE_ACTION(g_action_map_lookup_action(G_ACTION_MAP(gActions), EDITS[i])), !gSet.treeLocked);
}

static void onLock(GtkButton* b, gpointer d)
{
	(void)b; (void)d;
	gSet.treeLocked = !gSet.treeLocked;
	saveSettings();
	syncLock();
}

/* ------------------------------------------------------------------ context menus */

static void pathItem(GMenu* m, int label, const char* action, const char* path)
{
	GMenuItem* it = g_menu_item_new(T(label), NULL);
	g_menu_item_set_action_and_target_value(it, action, g_variant_new_string(path));
	g_menu_append_item(m, it);
	g_object_unref(it);
}

static void treeMenu(GtkWidget* w, const char* path, double x, double y)
{
	GMenu* m = g_menu_new();
	GMenu* s = menuSection(m);
	gboolean root = listHas(gSet.folders, path);
	gboolean dir = seenDir(path, root);

	pathItem(s, S_FILE_OPEN, "files.open", path);
	pathItem(s, S_COPY_PATH, "files.copy-path", path);
	pathItem(s, S_OPEN_FOLDER, "files.show", path);
	pathItem(s, listHas(gSet.favorites, path) ? S_FAV_REMOVE : S_FAV_ADD, "files.favourite", path);
	s = menuSection(m);
	if (dir) { pathItem(s, S_NEW_MARKDOWN, "files.new-file-in", path); pathItem(s, S_NEW_FOLDER, "files.new-folder-in", path); }
	if (!root) { pathItem(s, S_RENAME, "files.rename", path); pathItem(s, S_DELETE, "files.delete", path); }
	if (!dir) pathItem(s, S_CONVERT_TXT, "files.txt", path);
	if (dir)
	{
		s = menuSection(m);
		pathItem(s, S_OPEN_DEDICATED, "files.dedicated", path);
		pathItem(s, S_DEDICATED_SHORTCUT, "files.shortcut", path);
	}
	if (root)
	{
		s = menuSection(m);
		pathItem(s, listHas(gSet.pinned, path) ? S_FOLDER_UNPIN : S_FOLDER_PIN, "files.pin", path);
		pathItem(s, S_FOLDER_UP, "files.folder-up", path);
		pathItem(s, S_FOLDER_DOWN, "files.folder-down", path);
		pathItem(s, S_FOLDER_CLOSE_ONE, "files.close-folder", path);
	}
	popupMenu(w, m, x, y);
	g_object_unref(m);
}

static void onRowMenu(GtkGestureClick* g, int n, double x, double y, gpointer data)
{
	GtkWidget* w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
	const char* path = g_object_get_data(G_OBJECT(w), "path");
	(void)n; (void)data;
	if (path) treeMenu(w, path, x, y);
}

/* ------------------------------------------------------------------ the tree's rows */

static void onStar(GtkButton* b, gpointer d)
{
	const char* path = g_object_get_data(G_OBJECT(b), "path");
	(void)d;
	if (path) toggleFavourite(path);
}

/* GTK destroys rows as the tree shrinks or is made again: a star that goes leaves the list. */
static void starGone(gpointer data, GObject* star)
{
	(void)data;
	g_ptr_array_remove_fast(gStars, star);
}

static void setupRow(GtkSignalListItemFactory* f, GtkListItem* li, gpointer d)
{
	GtkWidget* ex = gtk_tree_expander_new();
	GtkWidget* box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	GtkWidget* icon = gtk_image_new();
	GtkWidget* label = gtk_label_new(NULL);
	GtkWidget* star = gtk_button_new();
	GtkGesture* g = gtk_gesture_click_new();

	(void)f; (void)d;
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_MIDDLE);
	gtk_label_set_xalign(GTK_LABEL(label), 0);
	gtk_widget_set_hexpand(label, TRUE);
	gtk_widget_add_css_class(star, "flat");
	gtk_widget_add_css_class(star, "fav-star");
	g_signal_connect(star, "clicked", G_CALLBACK(onStar), NULL);
	g_ptr_array_add(gStars, star);
	g_object_weak_ref(G_OBJECT(star), starGone, NULL);
	gtk_box_append(GTK_BOX(box), icon);
	gtk_box_append(GTK_BOX(box), label);
	gtk_box_append(GTK_BOX(box), star);
	gtk_tree_expander_set_child(GTK_TREE_EXPANDER(ex), box);
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), GDK_BUTTON_SECONDARY);
	g_signal_connect(g, "pressed", G_CALLBACK(onRowMenu), NULL);
	gtk_widget_add_controller(ex, GTK_EVENT_CONTROLLER(g));
	gtk_list_item_set_child(li, ex);
}

static void bindRow(GtkSignalListItemFactory* f, GtkListItem* li, gpointer d)
{
	GtkTreeListRow* row = gtk_list_item_get_item(li);
	GtkWidget* ex = gtk_list_item_get_child(li);
	GtkWidget* box = gtk_tree_expander_get_child(GTK_TREE_EXPANDER(ex));
	GtkWidget* icon = gtk_widget_get_first_child(box);
	GtkWidget* label = gtk_widget_get_next_sibling(icon);
	GtkWidget* star = gtk_widget_get_last_child(box);
	const char* path = rowPath(row);
	gboolean root = gtk_tree_list_row_get_depth(row) == 0;
	gboolean dir = seenDir(path, root);
	gboolean fav = listHas(gSet.favorites, path);
	char* name = g_path_get_basename(path);

	(void)f; (void)d;
	gtk_tree_expander_set_list_row(GTK_TREE_EXPANDER(ex), row);
	gtk_image_set_from_icon_name(GTK_IMAGE(icon), dir ? "folder-symbolic" : "text-x-generic-symbolic");
	if (root && !dir)
	{
		char* t = g_strdup_printf("%s (%s)", name, T(S_FOLDER_UNAVAILABLE));
		gtk_label_set_text(GTK_LABEL(label), t);
		g_free(t);
	}
	else gtk_label_set_text(GTK_LABEL(label), name);
	if (root && listHas(gSet.pinned, path)) gtk_widget_add_css_class(label, "heading");
	else gtk_widget_remove_css_class(label, "heading");
	gtk_widget_set_tooltip_text(ex, path);
	gtk_button_set_icon_name(GTK_BUTTON(star), fav ? "starred-symbolic" : "non-starred-symbolic");
	gtk_widget_set_tooltip_text(star, T(fav ? S_FAV_REMOVE : S_FAV_ADD));
	g_object_set_data_full(G_OBJECT(star), "path", g_strdup(path), g_free);
	g_object_set_data_full(G_OBJECT(ex), "path", g_strdup(path), g_free);
	g_free(name);
}

static void onActivate(GtkListView* v, guint pos, gpointer d)
{
	GtkTreeListRow* row = rowAt(pos);
	const char* path = rowPath(row);
	(void)v; (void)d;
	if (gtk_tree_list_row_is_expandable(row)) gtk_tree_list_row_set_expanded(row, !gtk_tree_list_row_get_expanded(row));
	else if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) docOpen(path, TRUE);
	g_object_unref(row);
}

static gboolean onTreeKey(GtkEventControllerKey* k, guint key, guint code, GdkModifierType mods, gpointer d)
{
	char* p;
	(void)k; (void)code; (void)mods; (void)d;
	if (key != GDK_KEY_Delete && key != GDK_KEY_F2) return FALSE;
	if (!(p = selectedPath())) return FALSE;
	if (key == GDK_KEY_Delete) deleteItem(p);
	else renameItem(p);
	g_free(p);
	return TRUE;
}

/* ------------------------------------------------------------------ favourites and recent */

static void onListRow(GtkListBox* box, GtkListBoxRow* row, gpointer d)
{
	const char* path = g_object_get_data(G_OBJECT(row), "path");
	(void)box; (void)d;
	if (!path) return;
	if (g_file_test(path, G_FILE_TEST_IS_DIR)) filesAddFolder(path);
	else if (g_file_test(path, G_FILE_TEST_IS_REGULAR)) docOpen(path, TRUE);
}

static void onFavMenu(GtkGestureClick* g, int n, double x, double y, gpointer data)
{
	GtkWidget* w = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
	GtkListBoxRow* row = gtk_list_box_get_row_at_y(GTK_LIST_BOX(w), (int)y);
	const char* path = row ? g_object_get_data(G_OBJECT(row), "path") : NULL;
	GMenu* m = g_menu_new();
	GMenu* s = menuSection(m);
	gboolean missing = FALSE;

	(void)n; (void)data;
	for (guint i = 0; i < gSet.favorites->len; i++) missing |= seen(gSet.favorites->pdata[i]) == 0;
	if (path)
	{
		pathItem(s, S_FAV_REMOVE, "files.favourite", path);
		pathItem(s, S_FAV_UP, "files.fav-up", path);
		pathItem(s, S_FAV_DOWN, "files.fav-down", path);
		s = menuSection(m);
	}
	g_menu_append(s, T(S_FAV_SORT_AZ), "files.fav-sort");
	if (missing) g_menu_append(s, T(S_FAV_REMOVE_MISSING), "files.fav-missing");
	g_menu_append(s, T(S_FAV_CLEAR), "files.fav-clear");
	popupMenu(w, m, x, y);
	g_object_unref(m);
}

static void onRecentMenu(GtkGestureClick* g, int n, double x, double y, gpointer data)
{
	GMenu* m = g_menu_new();
	(void)n; (void)data;
	g_menu_append(m, T(S_RECENT_HIDE), "files.hide-recent");
	popupMenu(gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g)), m, x, y);
	g_object_unref(m);
}

static void fillList(GtkWidget* box, GPtrArray* paths, guint max, gboolean filesOnly)
{
	GtkWidget* c;
	guint shown = 0;
	while ((c = gtk_widget_get_first_child(box))) gtk_list_box_remove(GTK_LIST_BOX(box), c);
	for (guint i = 0; i < paths->len && shown < max; i++)
	{
		const char* p = paths->pdata[i];
		int at = seen(p);   /* before the first answer: there, and a file */
		gboolean exists = at != 0, dir = at > 0 && (at & SEEN_DIR);
		GtkWidget *row, *line, *label;
		char *name, *text;

		if (filesOnly && (dir || !exists || !isMarkdown(p))) continue;
		row = gtk_list_box_row_new();
		line = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
		name = g_path_get_basename(p);
		text = exists ? g_strdup(name) : g_strdup_printf("%s %s", name, T(S_FAV_MISSING));
		label = gtk_label_new(text);
		gtk_label_set_xalign(GTK_LABEL(label), 0);
		gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_MIDDLE);
		if (!exists) gtk_widget_add_css_class(label, "missing");
		gtk_box_append(GTK_BOX(line), gtk_image_new_from_icon_name(filesOnly ? "document-open-recent-symbolic" : dir ? "folder-symbolic" : "starred-symbolic"));
		gtk_box_append(GTK_BOX(line), label);
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), line);
		gtk_widget_set_tooltip_text(row, p);
		g_object_set_data_full(G_OBJECT(row), "path", g_strdup(p), g_free);
		gtk_list_box_append(GTK_LIST_BOX(box), row);
		shown++;
		g_free(text);
		g_free(name);
	}
}

static void refreshLists(void)
{
	fillList(gFavList, gSet.favorites, G_MAXUINT, FALSE);
	gtk_widget_set_visible(gFavTitle, gSet.favorites->len > 0);
	gtk_widget_set_visible(gFavList, gSet.favorites->len > 0);
	fillList(gRecentList, gSet.recent, RECENT_SHOWN, TRUE);
	gtk_widget_set_visible(gRecentTitle, gSet.recentPanel);
	gtk_widget_set_visible(gRecentList, gSet.recentPanel);
	/* the stars in the tree follow */
	for (guint i = 0; i < gStars->len; i++)
	{
		const char* p = g_object_get_data(G_OBJECT(gStars->pdata[i]), "path");
		gboolean fav = p && listHas(gSet.favorites, p);
		gtk_button_set_icon_name(GTK_BUTTON(gStars->pdata[i]), fav ? "starred-symbolic" : "non-starred-symbolic");
		gtk_widget_set_tooltip_text(gStars->pdata[i], T(fav ? S_FAV_REMOVE : S_FAV_ADD));
	}
}

/* ------------------------------------------------------------------ the pane */

static GtkWidget* headerButton(const char* icon, const char* action)
{
	GtkWidget* b = gtk_button_new_from_icon_name(icon);
	gtk_widget_add_css_class(b, "flat");
	if (action) gtk_actionable_set_action_name(GTK_ACTIONABLE(b), action);
	return b;
}

static GtkWidget* listBox(GCallback onMenu)
{
	GtkWidget* l = gtk_list_box_new();
	GtkGesture* g = gtk_gesture_click_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(l), GTK_SELECTION_NONE);
	gtk_list_box_set_activate_on_single_click(GTK_LIST_BOX(l), TRUE);
	g_signal_connect(l, "row-activated", G_CALLBACK(onListRow), NULL);
	gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(g), GDK_BUTTON_SECONDARY);
	g_signal_connect(g, "pressed", onMenu, NULL);
	gtk_widget_add_controller(l, GTK_EVENT_CONTROLLER(g));
	gtk_widget_add_css_class(l, "navigation-sidebar");
	return l;
}

GtkWidget* filesPane(void)
{
	GtkWidget* pane = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget* head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	GtkWidget* body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	GtkWidget* scroll = gtk_scrolled_window_new();
	GtkListItemFactory* f = gtk_signal_list_item_factory_new();
	GtkEventController* k = gtk_event_controller_key_new();

	addFileActions();
	gStars = g_ptr_array_new();
	gSeen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	gAsking = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	g_timeout_add_seconds(4, seenAgain, NULL);
	gtk_widget_insert_action_group(GTK_WIDGET(gWin), "files", G_ACTION_GROUP(gActions));
	gtk_widget_add_css_class(pane, "pane");
	gtk_widget_set_size_request(pane, 160, 120);
	gTitle = paneTitle();
	gtk_box_append(GTK_BOX(head), gTitle);
	gLockBtn = headerButton("changes-prevent-symbolic", NULL);
	g_signal_connect(gLockBtn, "clicked", G_CALLBACK(onLock), NULL);
	gRefreshBtn = headerButton("view-refresh-symbolic", "files.refresh");
	gSortBtn = gtk_menu_button_new();
	gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(gSortBtn), "view-sort-ascending-symbolic");
	gtk_menu_button_set_has_frame(GTK_MENU_BUTTON(gSortBtn), FALSE);
	gAddBtn = headerButton("list-add-symbolic", "files.add-folder");
	gtk_box_append(GTK_BOX(head), gLockBtn);
	gtk_box_append(GTK_BOX(head), gRefreshBtn);
	gtk_box_append(GTK_BOX(head), gSortBtn);
	gtk_box_append(GTK_BOX(head), gAddBtn);
	gtk_box_append(GTK_BOX(pane), head);

	gFavTitle = paneTitle();
	gFavList = listBox(G_CALLBACK(onFavMenu));
	gRecentTitle = paneTitle();
	gRecentList = listBox(G_CALLBACK(onRecentMenu));
	gHint = gtk_label_new(NULL);
	gtk_label_set_wrap(GTK_LABEL(gHint), TRUE);
	gtk_label_set_xalign(GTK_LABEL(gHint), 0);
	gtk_widget_add_css_class(gHint, "pane-hint");
	gOpenBtn = gtk_button_new();
	gtk_actionable_set_action_name(GTK_ACTIONABLE(gOpenBtn), "files.add-folder");
	gtk_widget_set_margin_start(gOpenBtn, 8);
	gtk_widget_set_margin_end(gOpenBtn, 8);

	gRoots = g_list_store_new(GTK_TYPE_STRING_OBJECT);
	gTree = gtk_tree_list_model_new(G_LIST_MODEL(g_object_ref(gRoots)), FALSE, FALSE, childModel, NULL, NULL);
	gSel = gtk_single_selection_new(G_LIST_MODEL(gTree));
	gtk_single_selection_set_autoselect(gSel, FALSE);
	gtk_single_selection_set_can_unselect(gSel, TRUE);
	g_signal_connect(f, "setup", G_CALLBACK(setupRow), NULL);
	g_signal_connect(f, "bind", G_CALLBACK(bindRow), NULL);
	gTreeView = gtk_list_view_new(GTK_SELECTION_MODEL(gSel), f);
	gtk_list_view_set_single_click_activate(GTK_LIST_VIEW(gTreeView), TRUE);
	gtk_widget_add_css_class(gTreeView, "navigation-sidebar");
	g_signal_connect(gTreeView, "activate", G_CALLBACK(onActivate), NULL);
	g_signal_connect(k, "key-pressed", G_CALLBACK(onTreeKey), NULL);
	gtk_widget_add_controller(gTreeView, k);

	gtk_box_append(GTK_BOX(body), gFavTitle);
	gtk_box_append(GTK_BOX(body), gFavList);
	gtk_box_append(GTK_BOX(body), gRecentTitle);
	gtk_box_append(GTK_BOX(body), gRecentList);
	gtk_box_append(GTK_BOX(body), gHint);
	gtk_box_append(GTK_BOX(body), gOpenBtn);
	gtk_box_append(GTK_BOX(body), gTreeView);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), body);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_append(GTK_BOX(pane), scroll);
	syncLock();
	filesRefresh();
	return pane;
}

void filesApplyTexts(void)
{
	GMenu* m = g_menu_new();
	static const int SORT[] = { S_FOLDER_SORT_OPENED, S_FOLDER_SORT_AZ, S_FOLDER_SORT_ZA, S_FOLDER_SORT_MODIFIED };

	gtk_label_set_text(GTK_LABEL(gTitle), T(S_FILES_TITLE));
	gtk_label_set_text(GTK_LABEL(gFavTitle), T(S_FAV_TITLE));
	gtk_widget_set_tooltip_text(gFavTitle, T(S_FAV_TIP));
	gtk_label_set_text(GTK_LABEL(gRecentTitle), T(S_RECENT_TITLE));
	gtk_label_set_text(GTK_LABEL(gHint), T(S_FILES_EMPTY));
	gtk_button_set_label(GTK_BUTTON(gOpenBtn), T(S_FILES_OPEN_BTN));
	gtk_widget_set_tooltip_text(gRefreshBtn, T(S_REFRESH));
	gtk_widget_set_tooltip_text(gSortBtn, T(S_FOLDER_SORT_TITLE));
	gtk_widget_set_tooltip_text(gAddBtn, T(S_FOLDER_ADD));
	for (int i = 0; i < 4; i++)
	{
		GMenuItem* it = g_menu_item_new(T(SORT[i]), NULL);
		g_menu_item_set_action_and_target_value(it, "files.sort", g_variant_new_int32(i));
		g_menu_append_item(m, it);
		g_object_unref(it);
	}
	gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(gSortBtn), G_MENU_MODEL(m));
	g_object_unref(m);
	syncLock();
}
