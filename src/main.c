/**
  main.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The start: the command line, the texts in the language chosen, the folders Vigia writes to, and
  the single running copy (a second "vigia FILE" hands its files and folders to the first). A
  dedicated instance (--profile NAME) is a running copy of its own, with its own settings.
**/

#define UI_STRINGS_TABLE
#include "vigia.h"

#include <glib/gstdio.h>
#include <unistd.h>

int gLang = LANG_EN;
char* gConfigDir;
char* gStateDir;
char* gProfile;
char* gWebDir;
GtkApplication* gApp;

/* ------------------------------------------------------------------ texts */

const char* T(int id)
{
	if (id < 0 || id >= S_COUNT) return "";
	return STRINGS[gLang][id] ? STRINGS[gLang][id] : STRINGS[LANG_EN][id];
}

char* trv(int id, const char* const* args)
{
	const char* t = T(id);
	GString* s = g_string_new(NULL);
	int count = 0;

	while (args[count]) count++;
	for (const char* p = t; *p; p++)
	{
		if (p[0] == '{' && g_ascii_isdigit(p[1]) && p[2] == '}')
		{
			int n = p[1] - '0';
			g_string_append(s, n < count ? args[n] : "");
			p += 2;
		}
		else g_string_append_c(s, *p);
	}
	return g_string_free(s, FALSE);
}

const char* itos(long v)
{
	static char buf[8][24];
	static int next;
	char* b = buf[next++ & 7];

	snprintf(b, sizeof buf[0], "%ld", v);
	return b;
}

/* The set of "{n}" a text uses, as a bit mask, so two languages can be compared. */
static unsigned placeholders(const char* t)
{
	unsigned m = 0;
	for (const char* p = t; *p; p++)
		if (p[0] == '{' && g_ascii_isdigit(p[1]) && p[2] == '}') m |= 1u << (p[1] - '0');
	return m;
}

int placeholdersMatch(const char* a, const char* b)
{
	return placeholders(a) == placeholders(b);
}

const char* langCode(int lang)
{
	return lang == LANG_ES ? "es" : lang == LANG_JA ? "ja" : "en";
}

/* "_Open..." -> "Open...", and the Japanese form "NAME(_F)" -> "NAME": the menu's access key is
 * not shown elsewhere. */
char* menuText(int id)
{
	GString* s = g_string_new(NULL);
	const char* t = T(id);
	const char* key = strstr(t, "(_");

	for (const char* p = t; *p; p++)
	{
		if (key && p == key && p[2] && p[3] == ')') { p += 3; continue; }
		if (*p != '_') g_string_append_c(s, *p);
	}
	return g_string_free(s, FALSE);
}

/* ------------------------------------------------------------------ folders */

void setDataRoot(const char* dir)
{
	char* abs = g_canonicalize_filename(dir, NULL);

	g_free(gConfigDir); g_free(gStateDir);
	gConfigDir = g_build_filename(abs, "config", NULL);
	gStateDir = g_build_filename(abs, "state", NULL);
	g_free(abs);
}

static void defaultFolders(void)
{
	if (gProfile)
	{
		gConfigDir = g_build_filename(g_get_user_config_dir(), "vigia", "profiles", gProfile, NULL);
		gStateDir = g_build_filename(g_get_user_state_dir(), "vigia", "profiles", gProfile, NULL);
	}
	else
	{
		gConfigDir = g_build_filename(g_get_user_config_dir(), "vigia", NULL);
		gStateDir = g_build_filename(g_get_user_state_dir(), "vigia", NULL);
	}
}

/* The program's own files: beside it while it runs from build/ (build/bin/../../), otherwise in
 * the shared folder of its prefix (/usr/bin/../share/vigia). */
static char* gShareDir;

static void findShareDir(void)
{
	char* exe = g_file_read_link("/proc/self/exe", NULL);
	char* bin = exe ? g_path_get_dirname(exe) : g_strdup(".");
	char* tree = g_build_filename(bin, "..", "..", "web", "index.html", NULL);

	if (g_file_test(tree, G_FILE_TEST_EXISTS)) gShareDir = g_canonicalize_filename("../..", bin);
	else gShareDir = g_canonicalize_filename("../share/vigia", bin);
	gWebDir = g_build_filename(gShareDir, "web", NULL);
	g_free(tree);
	g_free(bin);
	g_free(exe);
}

char* findShared(const char* name)
{
	return g_build_filename(gShareDir, name, NULL);
}

/* ------------------------------------------------------------------ the command line */

typedef struct {
	const char* selftest;
	const char* data;
	const char* profile;
	const char* shot;
	const char* window;                 /* main, about, theme, spell, layout or update */
	const char* view;                   /* visual, source or preview */
	const char* lang;
	const char* theme;
	const char* accent;
	const char* size;
	gboolean help, version;
	const char* bad;
} Args;

static Args gArgs;
GtkWidget* gDialog;

static void usage(FILE* f)
{
	fprintf(f,
		"Usage: vigia [--profile NAME] [--data DIR] [FILE|FOLDER...]\n"
		"       vigia --selftest=LOG\n"
		"       vigia --shot=FILE.png [--window=...] [--view=...] [--lang=...] [--theme=...]\n"
		"             [--accent=NAME] [--size=WxH]\n"
		"       vigia -h | --help | --version\n"
		"Write Markdown visually and see it as GitHub shows it.\n\n"
		"  FILE                open a Markdown file in a tab (in the Vigia already open, if any)\n"
		"  FOLDER              add a folder to the Files panel\n"
		"  --profile NAME      start a dedicated instance: a Vigia of its own, with its own window,\n"
		"                      settings, folders and tabs, separate from the main one\n"
		"  --data DIR          keep the settings and the recovery drafts in DIR instead of the user's\n"
		"                      folders, to try Vigia with throw-away data; such a Vigia does not take\n"
		"                      over the user's running one\n"
		"  --selftest=LOG      check the files, the texts, the editor page, the signatures and the\n"
		"                      updates with throw-away data, and write the result to LOG; it opens a\n"
		"                      window, so it needs a display (as xvfb-run)\n"
		"  --shot=FILE.png     draw a window with the sample document into a picture and exit,\n"
		"                      without reading or writing the settings; with\n"
		"                      --window=main|about|theme|spell|layout|update,\n"
		"                      --view=visual|source|preview,\n"
		"                      --lang=en|es|ja, --theme=system|light|dark, --accent=NAME and --size=WxH\n"
		"  -h, --help          print this help\n"
		"  --version           print the version\n\n"
		"Exit status: 0 when all went well, 1 on an error, 2 for an unknown option; with\n"
		"--selftest, the number of failures.\n");
}

static const char* value(const char* arg, const char* name)
{
	size_t n = strlen(name);
	return !strncmp(arg, name, n) && arg[n] == '=' ? arg + n + 1 : NULL;
}

/* Only the options that change how Vigia starts; the files and folders are read by the running
 * copy (onCommandLine), so a second vigia hands them over. */
static void parseArgs(int argc, char** argv)
{
	for (int i = 1; i < argc; i++)
	{
		const char* a = argv[i];
		const char* v;

		if (a[0] != '-') continue;
		if (!strcmp(a, "--help") || !strcmp(a, "-h")) gArgs.help = TRUE;
		else if (!strcmp(a, "--version")) gArgs.version = TRUE;
		else if (!strcmp(a, "--data") && i + 1 < argc) gArgs.data = argv[++i];
		else if ((v = value(a, "--data"))) gArgs.data = v;
		else if (!strcmp(a, "--profile") && i + 1 < argc) gArgs.profile = argv[++i];
		else if ((v = value(a, "--profile"))) gArgs.profile = v;
		else if ((v = value(a, "--selftest"))) gArgs.selftest = v;
		else if ((v = value(a, "--shot"))) gArgs.shot = v;
		else if ((v = value(a, "--window"))) gArgs.window = v;
		else if ((v = value(a, "--view"))) gArgs.view = v;
		else if ((v = value(a, "--lang"))) gArgs.lang = v;
		else if ((v = value(a, "--theme"))) gArgs.theme = v;
		else if ((v = value(a, "--accent"))) gArgs.accent = v;
		else if ((v = value(a, "--size"))) gArgs.size = v;
		else if (!gArgs.bad) gArgs.bad = a;
	}
}

static int langFromCode(const char* c)
{
	if (!g_ascii_strcasecmp(c, "es")) return LANG_ES;
	if (!g_ascii_strcasecmp(c, "ja")) return LANG_JA;
	return LANG_EN;
}

/* Letters, digits and _ only. A name with letters of other alphabets would be left as a row of _,
 * the same for many names: a short code made from the name tells them apart. */
char* profileKey(const char* name)
{
	char* k = g_strdup(name);
	for (char* p = k; *p; p++)
		if (!g_ascii_isalnum(*p)) *p = '_';
	if (!g_str_is_ascii(name))
	{
		char* code = g_compute_checksum_for_string(G_CHECKSUM_SHA256, name, -1);
		char* own = g_strdup_printf("%s_%.6s", k, code);
		g_free(code);
		g_free(k);
		k = own;
	}
	return k;
}

/* A profile whose name has letters of other alphabets was kept in a folder named with _ alone.
 * Its settings and its state move to the folder of the name's own key, once, when that one is new. */
static void adoptPlainProfile(const char* name, const char* key)
{
	const char* const roots[] = { g_get_user_config_dir(), g_get_user_state_dir() };
	char* plain;

	if (g_str_is_ascii(name)) return;
	plain = g_strdup(name);
	for (char* p = plain; *p; p++)
		if (!g_ascii_isalnum(*p)) *p = '_';
	for (unsigned i = 0; i < G_N_ELEMENTS(roots); i++)
	{
		char* from = g_build_filename(roots[i], "vigia", "profiles", plain, NULL);
		char* to = g_build_filename(roots[i], "vigia", "profiles", key, NULL);

		if (g_file_test(from, G_FILE_TEST_IS_DIR) && !g_file_test(to, G_FILE_TEST_EXISTS)) g_rename(from, to);
		g_free(from);
		g_free(to);
	}
	g_free(plain);
}

/* ------------------------------------------------------------------ screenshots */

/* The window as GTK draws it; the editor page is drawn by WebKit's own process, so it is laid
 * over the picture from WebKit's snapshot of the shown tab. */
static cairo_surface_t* surfaceOf(GdkTexture* t)
{
	int w = gdk_texture_get_width(t), h = gdk_texture_get_height(t);
	cairo_surface_t* s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_surface_flush(s);
	gdk_texture_download(t, cairo_image_surface_get_data(s), cairo_image_surface_get_stride(s));
	cairo_surface_mark_dirty(s);
	return s;
}

static GdkTexture* drawWidget(GtkWidget* w, int scale)
{
	int width = gtk_widget_get_width(w), height = gtk_widget_get_height(w);
	GdkPaintable* p = gtk_widget_paintable_new(w);
	GtkSnapshot* s = gtk_snapshot_new();
	GskRenderNode* node;
	GdkTexture* tex = NULL;

	gtk_snapshot_scale(s, scale, scale);
	gdk_paintable_snapshot(p, s, width, height);
	node = gtk_snapshot_free_to_node(s);
	if (node)
	{
		tex = gsk_renderer_render_texture(gtk_native_get_renderer(GTK_NATIVE(w)), node, &GRAPHENE_RECT_INIT(0, 0, width * scale, height * scale));
		gsk_render_node_unref(node);
	}
	g_object_unref(p);
	return tex;
}

static gboolean gShotFailed;

static void shotDone(gboolean ok, const char* why)
{
	if (!ok) fprintf(stderr, "vigia: no picture in %s: %s\n", gArgs.shot, why);
	gShotFailed = !ok;
	g_application_quit(G_APPLICATION(gApp));
}

/* Whether the page's picture has text in it: a blank page holds a few flat colours, the edges of
 * letters many shades. */
static gboolean drawn(cairo_surface_t* s)
{
	const unsigned char* p = cairo_image_surface_get_data(s);
	int w = cairo_image_surface_get_width(s), h = cairo_image_surface_get_height(s), stride = cairo_image_surface_get_stride(s);
	guint32 seen[24];
	unsigned n = 0;

	for (int y = 0; y < h && n < G_N_ELEMENTS(seen); y += 3)
		for (int x = 0; x < w && n < G_N_ELEMENTS(seen); x += 3)
		{
			guint32 c;
			unsigned i = 0;
			memcpy(&c, p + (size_t)y * (size_t)stride + (size_t)x * 4, 4);
			while (i < n && seen[i] != c) i++;
			if (i == n) seen[n++] = c;
		}
	return n == G_N_ELEMENTS(seen);
}

static void gotPage(GObject* src, GAsyncResult* res, gpointer data)
{
	GtkWidget* view = GTK_WIDGET(src);
	int scale = gtk_widget_get_scale_factor(view);
	GdkTexture* page = webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(src), res, NULL);
	GdkTexture* win = drawWidget(GTK_WIDGET(gWin), scale);
	graphene_rect_t r;
	gboolean ok = FALSE;
	const char* why = "the window could not be drawn";

	(void)data;
	if (win && page && gtk_widget_compute_bounds(view, GTK_WIDGET(gWin), &r))
	{
		cairo_surface_t* out = surfaceOf(win);
		cairo_surface_t* web = surfaceOf(page);
		cairo_t* cr = cairo_create(out);
		cairo_translate(cr, r.origin.x * scale, r.origin.y * scale);
		cairo_scale(cr, r.size.width * scale / gdk_texture_get_width(page), r.size.height * scale / gdk_texture_get_height(page));
		cairo_set_source_surface(cr, web, 0, 0);
		cairo_paint(cr);
		cairo_destroy(cr);
		if (!drawn(web)) why = "the page came out blank";
		else if (cairo_surface_write_to_png(out, gArgs.shot) == CAIRO_STATUS_SUCCESS) ok = TRUE;
		else why = "the file could not be written";
		cairo_surface_destroy(web);
		cairo_surface_destroy(out);
	}
	if (page) g_object_unref(page);
	if (win) g_object_unref(win);
	shotDone(ok, why);
}

static gboolean takeShot(gpointer data)
{
	(void)data;
	if (!gDialog && gCur)
	{
		webkit_web_view_get_snapshot(WEBKIT_WEB_VIEW(gCur->view), WEBKIT_SNAPSHOT_REGION_VISIBLE, WEBKIT_SNAPSHOT_OPTIONS_NONE, NULL, gotPage, NULL);
		return G_SOURCE_REMOVE;
	}
	{
		GdkTexture* tex = drawWidget(gDialog ? gDialog : GTK_WIDGET(gWin), gtk_widget_get_scale_factor(GTK_WIDGET(gWin)));
		gboolean ok = tex && gdk_texture_save_to_png(tex, gArgs.shot);
		if (tex) g_object_unref(tex);
		shotDone(ok, "the window could not be drawn or written");
	}
	return G_SOURCE_REMOVE;
}

static void answerNothing(int choice, gpointer data) { (void)choice; (void)data; }

#define SHOT_STEP 200
#define SHOT_WAIT 30000

/* The sample is in the page once its words are counted; a picture taken before shows it empty. */
static gboolean openForShot(gpointer data)
{
	static int waited;
	const char* w = gArgs.window ? gArgs.window : "main";

	(void)data;
	if (!gCur || !gCur->ready || !gCur->words)
	{
		if ((waited += SHOT_STEP) < SHOT_WAIT) return G_SOURCE_CONTINUE;
		shotDone(FALSE, "the editor page did not load the document");
		return G_SOURCE_REMOVE;
	}
	if (!strcmp(w, "about")) showAbout();
	else if (!strcmp(w, "theme")) showTheme();
	else if (!strcmp(w, "spell")) showSpellDialog();
	else if (!strcmp(w, "layout")) showLayoutDialog();
	else if (!strcmp(w, "update"))
	{
		char* next = g_strdup_printf("%d.%d.0", VIGIA_VER_MAJOR, VIGIA_VER_MINOR + 1);
		showNewVersion(next, TRUE, answerNothing, NULL);
		g_free(next);
	}
	g_timeout_add(2500, takeShot, NULL);   /* the diagrams and the dialog are drawn */
	return G_SOURCE_REMOVE;
}

/* ------------------------------------------------------------------ the application */

static gboolean gStarted;

static void startWindow(void)
{
	if (gStarted) return;
	gStarted = TRUE;
	themeInit();
	refreshTheme();
	spellInit();
	webInit();
	buildWindow();
	if (gArgs.shot)
	{
		int w, h;
		if (gArgs.size && sscanf(gArgs.size, "%dx%d", &w, &h) == 2) gtk_window_set_default_size(gWin, w, h);
		gtk_window_present(gWin);
		g_timeout_add(SHOT_STEP, openForShot, NULL);
		return;
	}
	filesStartup();
	gtk_window_present(gWin);
	updateInit();
}

/* The first vigia and every later "vigia FILE..." come here, in the running copy: a tab for each
 * file, the Files panel for each folder, and the window brought to the front. */
static int onCommandLine(GApplication* app, GApplicationCommandLine* cl, gpointer data)
{
	int argc;
	char** argv = g_application_command_line_get_arguments(cl, &argc);
	gboolean first = !gStarted;

	(void)app; (void)data;
	startWindow();
	for (int i = 1; i < argc; i++)
	{
		GFile* f;
		char* path;

		if (argv[i][0] == '-')
		{
			if ((!strcmp(argv[i], "--data") || !strcmp(argv[i], "--profile")) && i + 1 < argc) i++;
			continue;
		}
		f = g_application_command_line_create_file_for_arg(cl, argv[i]);
		path = g_file_get_path(f);
		if (path && g_file_test(path, G_FILE_TEST_IS_DIR)) filesAddFolder(path);
		else if (path) docOpen(path, FALSE);
		g_free(path);
		g_object_unref(f);
	}
	if (!first) gtk_window_present(gWin);
	g_strfreev(argv);
	return 0;
}

int main(int argc, char** argv)
{
	GApplicationFlags flags = G_APPLICATION_HANDLES_COMMAND_LINE;
	char* appId;
	int rc;

	parseArgs(argc, argv);
	if (gArgs.help) { usage(stdout); return 0; }
	if (gArgs.version) { printf("vigia %s\n", VIGIA_VERSION_STR); return 0; }
	if (gArgs.bad) { fprintf(stderr, "vigia: unknown option %s\n", gArgs.bad); usage(stderr); return 2; }

	if (gArgs.profile && *gArgs.profile)
	{
		gProfile = profileKey(gArgs.profile);
		adoptPlainProfile(gArgs.profile, gProfile);
	}
	defaultFolders();
	findShareDir();
	if (gArgs.data) setDataRoot(gArgs.data);
	if (gArgs.selftest) return selfTest(gArgs.selftest);

	loadSettings();
	gLang = gSet.lang;
	if (gArgs.shot)
	{
		/* the pictures use the default settings and the sample: nothing of this computer */
		gNoSave = 1;
		loadSettings();
		if (gArgs.lang) gSet.lang = gLang = langFromCode(gArgs.lang);
		if (gArgs.theme) gSet.theme = !strcmp(gArgs.theme, "dark") ? THEME_DARK : !strcmp(gArgs.theme, "light") ? THEME_LIGHT : THEME_SYSTEM;
		if (gArgs.accent) gSet.accent = accentFromKey(gArgs.accent);
		if (gArgs.view) gSet.mode = !strcmp(gArgs.view, "source") ? MODE_SOURCE : !strcmp(gArgs.view, "preview") ? MODE_PREVIEW : MODE_VISUAL;
	}
	/* a test copy (pictures, throw-away data) never takes over the user's running Vigia */
	if (gArgs.shot || gArgs.data) flags |= G_APPLICATION_NON_UNIQUE;

	netSetAgent();
	appId = gProfile ? g_strconcat(APP_ID, ".Profile_", gProfile, NULL) : g_strdup(APP_ID);
	gApp = gtk_application_new(appId, flags);
	g_free(appId);
	g_signal_connect(gApp, "command-line", G_CALLBACK(onCommandLine), NULL);
	rc = g_application_run(G_APPLICATION(gApp), argc, argv);
	g_object_unref(gApp);
	if (gShotFailed) return 1;
	if (rc == 0 && updateRelaunch()) return 1;   /* reached only when starting the new Vigia failed */
	return rc;
}
