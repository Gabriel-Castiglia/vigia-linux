/**
  vigia.h
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  What the modules share. The editor itself is a web page (web/: TOAST UI Editor, marked, Mermaid,
  KaTeX), shared by every version of Vigia, shown by WebKitGTK; this program is everything
  around it: tabs, files, the panes, saving, the watch for changes made by other programs, spell
  check, export and updates. Each module says at its top what it does.
**/

#ifndef VIGIA_H
#define VIGIA_H

#include <gtk/gtk.h>
#include <json-glib/json-glib.h>
#include <webkit/webkit.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ui_strings.h"
#include "version.h"

#define APP_ID          "io.github.gabriel_castiglia.Vigia"
#define APP_NAME        "Vigía"
#define APP_AUTHOR      "Gabriel Castiglia"
#define VIGIA_REPO      "Gabriel-Castiglia/vigia-linux"
#define WINDOWS_REPO    "github.com/Gabriel-Castiglia/vigia-windows"
#define MAC_REPO        "github.com/Gabriel-Castiglia/vigia"

#define ACCENT_COUNT    12

enum { THEME_SYSTEM = 0, THEME_LIGHT = 1, THEME_DARK = 2 };
enum { MODE_VISUAL = 0, MODE_SOURCE = 1, MODE_PREVIEW = 2 };
enum { SIDE_LEFT = 0, SIDE_RIGHT = 1 };
enum { START_RESTORE = 0, START_CLEAN = 1, START_PINNED = 2 };
enum { SORT_OPENED = 0, SORT_AZ = 1, SORT_ZA = 2, SORT_MODIFIED = 3 };

/* ------------------------------------------------------------------ main.c: texts, folders, start */

extern int gLang;
const char* T(int id);
/* The text with "{0}", "{1}"... filled in from a NULL-terminated list; the caller frees it. */
char* trv(int id, const char* const* args);
#define TR(id, ...) trv((id), (const char* const[]){ __VA_ARGS__, NULL })
const char* itos(long v);               /* a number as text, in one of a few rotating buffers */
int  placeholdersMatch(const char* a, const char* b);
const char* langCode(int lang);         /* "en", "es", "ja": what the editor page takes */
char* menuText(int id);                 /* a menu text without its access key, for a tooltip or button */
char* profileKey(const char* name);     /* a profile's name as part of a D-Bus name and of a folder */

/* Settings and drafts live in ~/.config/vigia and ~/.local/state/vigia; a dedicated instance
 * (--profile NAME) has its own pair under profiles/NAME. --data moves both. */
extern char* gConfigDir;
extern char* gStateDir;
extern char* gProfile;                  /* NULL for the main instance */
extern char* gWebDir;                   /* the editor page: web/ beside the program, or the installed copy */
void setDataRoot(const char* dir);
char* findShared(const char* name);     /* a file of /usr/share/vigia (or of the source tree) */

/* ------------------------------------------------------------------ settings.c */

typedef struct {
	int lang, theme, accent, mode;
	int readOnly, autoSave, spell, restoreTabs, previewTab;
	int filesPanel, outline, searchPanel, recentPanel, treeLocked;
	int filesSide, outlineSide, sideRows;   /* where the panes go; sideRows: one above the other */
	int sideWidth, textWidth;
	double zoom;
	int width, height, maximized;
	int startup, folderSort;
	int checkUpdates;  gint64 lastCheck;
	int sampleShown, sampleHidden;
	int activeTab;
	GPtrArray* recent;                  /* every list holds char* paths or words */
	GPtrArray* folders;
	GPtrArray* pinned;
	GPtrArray* favorites;
	GPtrArray* openTabs;
	GPtrArray* spellLangs;
	GPtrArray* spellWords;
} Settings;

extern Settings gSet;
extern int gNoSave;                     /* screenshots and the self-test leave the settings alone */
void loadSettings(void);
void saveSettings(void);
gboolean listHas(GPtrArray* list, const char* s);
gboolean listRemove(GPtrArray* list, const char* s);
void listToFront(GPtrArray* list, const char* s, guint max);
GPtrArray* listNew(void);
void addRecent(const char* path);

/* ------------------------------------------------------------------ theme.c */

typedef struct { const char* key; int name; unsigned deep, bright; } Accent;
extern const Accent ACCENTS[ACCENT_COUNT];
extern int gDark;
void themeInit(void);                   /* follows the system's light or dark choice */
void refreshTheme(void);                /* palette, CSS and icon for gSet.theme and gSet.accent */
extern void (*themeChanged)(void);      /* the window: called when the system turns light or dark */
GdkTexture* iconTexture(int accent, int size);
int  accentFromKey(const char* key);
int  accentDefault(void);

/* ------------------------------------------------------------------ files.c: paths the page may reach */

gboolean isPicture(const char* path);
gboolean isMarkdown(const char* path);  /* what opens in a tab: Markdown and plain text */
gboolean isViewable(const char* path);  /* what a link may open in its own viewer: pictures and PDF */
const char* mimeFor(const char* path);
char* docUrl(const char* path);         /* vigia-doc://doc/<path>, each part escaped */
char* docBase(const char* docPath);     /* the address of the document's folder, with a final slash */
char* docPathFromUrl(const char* url);  /* NULL when it is not a vigia-doc address */
gboolean pathInside(const char* path, const char* root);
gboolean mayReach(const char* path, const char* docPath, GPtrArray* roots);
char* wikiKey(const char* name);
char* wikiResolve(const char* name, const char* docDir, GPtrArray* roots);
char* wikiFindFile(const char* name, const char* docDir, GPtrArray* roots);
void  wikiForget(void);
typedef struct { gboolean bom, crlf, utf8; } TextForm;   /* how a file is written; utf8: in UTF-8, the only encoding Vigia writes */
char* readDocument(const char* path, TextForm* form, GError** error);
char* withEndings(const char* text, const char* disk, gboolean crlf);
gboolean writeDocument(const char* path, const char* text, const char* disk, gboolean bom, gboolean crlf, GError** error);
gboolean deleteTree(const char* path, GError** error);   /* a file, or a folder with all it holds; a link goes, not what it points to */
char* embedPictures(const char* body, const char* docPath, GPtrArray* roots);
char* uniqueName(const char* dir, const char* base, const char* ext);
char* stemOf(const char* path);         /* the file's name without folder or extension */
extern const char* const MARKDOWN_EXT[];   /* ".md"...; ends with NULL */

/* ------------------------------------------------------------------ doc.c: one tab, one document */

typedef struct Doc {
	guint id;                           /* callbacks find a document by it: a closed one is simply not found */
	GtkWidget* view;                    /* the WebKitWebView with the editor page */
	GtkWidget* tab;                     /* the notebook's tab: name and close button */
	GtkWidget* name;
	char* path;                         /* NULL: untitled */
	char* diskText;                     /* the text last read from or written to the file */
	gboolean ready, dirty, passing, sample, bom, crlf;
	gboolean notUtf8;                   /* the file is in another encoding: shown, never written over */
	gint64 lostAt; int lost;            /* when its page's process last died, and how many times in a row */
	gboolean changePending, changeAgain, changedOnDisk, saving;
	gboolean askingSave;                /* a save by hand is asking about a change on disk (doc.c saveWith) */
	gint64 lastEditSeq;
	int words;
	JsonNode* outline;                  /* the page's headings, for the Contents pane */
	GFileMonitor* monitor;
	guint autosave;
	char* recoveryId;
	char* pendingPath;                  /* opened before the page was ready */
	char* pendingText;                  /* a recovered draft, given to the page once it is ready */
} Doc;

extern GPtrArray* gDocs;                /* in tab order */
extern Doc* gCur;
Doc* docNew(void);
Doc* docById(guint id);
void docStartup(void);
void docOpen(const char* path, gboolean passing);
void docShow(Doc* d);
/* What runs once something asked for is over: done is FALSE when it was cancelled or failed. */
typedef void (*Then)(gboolean done, gpointer data);
Doc* docByPath(const char* path);
void docClose(Doc* d, Then then, gpointer data);
void docCloseList(GArray* ids);         /* of guint; one after the other, a Cancel stops there; frees the list */
void docCloseAll(Then then, gpointer data);
void docPageLost(Doc* d);               /* its page's process died: what the new page will load is set aside */
void docsLock(void);                    /* read only on every page, as the switch and the file say */
void docReopenStored(void);             /* the tabs noted by docStoreTabs that are not open now */
void docSave(Doc* d, gboolean dialog);
void docReopenClosed(void);
void docMessage(Doc* d, JsonObject* m);
void docsEach(const char* body, GVariant* args);   /* the same call on every page */
void docMoved(const char* from, const char* to);   /* a file or folder renamed or moved in the Files panel */
void docDeleted(const char* path);                 /* a file or folder deleted in the Files panel */
void docSetPassing(Doc* d, gboolean on);
void docLoadSample(void);
void docStoreTabs(void);
void docAutosaveAll(void);
const char* docTitle(Doc* d);

/* ------------------------------------------------------------------ web.c: the editor page */

typedef void (*JsDone)(JSCValue* result, gpointer data);
void webInit(void);
GtkWidget* webNew(Doc* d);
void js(Doc* d, const char* body, GVariant* args, JsDone done, gpointer data);
GVariant* jsArgs(const char* types, ...);         /* pairs name, value; types: s string, i int, b boolean, d double */
void webPrint(Doc* d);
void openLink(Doc* d, const char* href);

/* ------------------------------------------------------------------ window.c */

extern GtkApplication* gApp;
extern GtkWindow* gWin;
extern GtkWidget* gNotebook;
void buildWindow(void);
void applyTexts(void);
void flash(const char* text);
void showMessage(const char* text);
void ask(const char* title, const char* text, const char* const* buttons, int def,
         void (*answer)(int choice, gpointer data), gpointer data);
void askWithCancel(const char* title, const char* text, const char* const* buttons, int def, int cancel,
                   void (*answer)(int choice, gpointer data), gpointer data);
void openUri(const char* uri);
void showInFolder(const char* path);
void launchFile(const char* path);
void runCommand(const char* cmd);
void editorExec(const char* cmd, GVariant* payload);
void refreshDocUi(void);                /* title, status, toolbar state and tab names */
void refreshTab(Doc* d);
void findCount(int index, int total);
void rebuildMenu(void);
GMenuModel* menuBarModel(void);
GMenu* menuSection(GMenu* parent);
void popupMenu(GtkWidget* at, GMenu* m, double x, double y);   /* a menu at a point of a widget */
void dialogFilter(GtkFileDialog* fd, const char* name, const char* const* suffixes);
void arrangePanes(void);
void showFindBar(gboolean replace, const char* query);
extern GtkWidget* gDialog;              /* the dialog open for a screenshot */

/* ------------------------------------------------------------------ panel.c: Files pane */

GtkWidget* filesPane(void);
void filesApplyTexts(void);
void filesRefresh(void);
void filesAddFolder(const char* path);
void filesStartup(void);
void filesCurrentChanged(void);
void filesDeleteForGood(const char* path);
void pickFolder(void);

/* ------------------------------------------------------------------ panes.c: Contents and Search */

GtkWidget* paneTitle(void);
GtkWidget* outlinePane(void);
void outlineShow(Doc* d);
GtkWidget* searchPane(void);
void searchFocus(void);
void panesApplyTexts(void);

/* ------------------------------------------------------------------ spell.c */

void spellInit(void);
void spellReload(void);
GPtrArray* spellBad(JsonArray* words);  /* the words no chosen language knows */
char** spellSuggest(const char* word);
void spellIgnore(const char* word);
void spellAddWord(const char* word);
GPtrArray* spellDictionaries(void);    /* the language tags the system has dictionaries for */
gboolean spellInstallDictionary(const char* dic, GError** error);
char* spellLangName(const char* tag);

/* ------------------------------------------------------------------ dialogs.c */

void showAbout(void);
void showTheme(void);
void showSpellDialog(void);
void showLayoutDialog(void);
void askInsert(int kind);               /* 0 table, 1 link, 2 picture */
void askName(const char* title, const char* initial, void (*done)(const char* name, gpointer), gpointer data);
void showNewVersion(const char* version, gboolean installable, void (*answer)(int choice, gpointer data), gpointer data);

/* ------------------------------------------------------------------ export.c */

void exportHtml(Doc* d);
void exportWrite(Doc* d, JsonObject* m);
char* katexInline(GError** error);
void convertToTxt(const char* path);

/* ------------------------------------------------------------------ net.c */

typedef void (*Progress)(int percent, gpointer data);
typedef struct { char* tag; char* page; GHashTable* assets; } Release;

void     netSetAgent(void);
GBytes*  netGet(const char* url, GError** error);
gboolean netDownload(const char* url, const char* path, Progress p, gpointer data, GError** error);
Release* releaseLatest(const char* repo, GError** error);
Release* releaseParse(const char* json, GError** error);
const char* releaseAsset(Release* r, const char* name);
void     releaseFree(Release* r);
int      versionCmp(const char* a, const char* b);
gboolean versionNewer(const char* tag, const char* mine);
gboolean versionValid(const char* s);

/* ------------------------------------------------------------------ signature.c (also in install-update) */

#define RELEASE_ID      "vigia-linux"   /* this program's name in what is signed of a release */
extern const char* const RELEASE_KEYS[2];
gboolean signatureValid(const guint8* data, gsize len, const char* sigBase64, const char* keyBase64);
gboolean releaseSigned(const guint8* data, gsize len, const char* sigBase64);
char*    releaseManifest(const guint8* data, gsize len, const char* version);
gboolean fileSigned(const char* path, const char* version, const char* sigBase64);
#define WRONG_CALL      2               /* install-update's exit status for wrong arguments, or when not root */
#define PACKAGE_REFUSED 3               /* install-update's exit status for a package it will not install */

/* ------------------------------------------------------------------ update.c */

char* debAssetName(const char* version);
char** installCommand(const char* deb, const char* version, const char* sigBase64);   /* pkexec install-update DEB VERSION SIGNATURE */
void updateInit(void);                  /* the daily check, a little after the start */
void updateCheck(gboolean interactive);
gboolean updateJustInstalled(void);  /* the first start after an update: the same tabs again */
gboolean updateRelaunch(void);          /* main(): start the new Vigia after the update */

/* ------------------------------------------------------------------ selftest.c */

int selfTest(const char* logPath);

#endif
