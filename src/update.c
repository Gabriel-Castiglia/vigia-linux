/**
  update.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Updates that install themselves: "Check for updates" in the Help menu and the About window, and
  once a day by itself. When GitHub has a newer release, one question (Update now / What's new /
  Later), and then everything happens alone: the package is downloaded with its signature
  (vigia_<version>_<arch>.deb.sigv2, made with one of the two release keys over the program, the
  version and the package's SHA-256, signature.c); a package without a valid one for the version
  offered is deleted and never installed, and of a release without that file only the page is offered.
  Every document with changes is saved or asked about. Then pkexec (which asks for the
  administrator password) runs install-update as root: it copies the package where only root can
  write, checks the signature again on that copy and that it is the version offered, and installs
  the copy with apt-get, so a package changed in the meantime, or another signed release put in
  its place, is refused (install_update.c). Then the new Vigia starts with the same tabs. Anyone may
  still download, install and share the package; what the signature stops is an automatic update to
  a release published by someone else.
**/

#include "vigia.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <unistd.h>

#define DAY  (24 * 3600)

static gboolean gUpdating;              /* a check or a download: "Check for updates" never runs twice */
static gboolean gRelaunch;

/* ------------------------------------------------------------------ the package */

/* The package of a version, as tools/make_deb.sh names it: Vigía is published for amd64 only. */
char* debAssetName(const char* version)
{
	return g_strdup_printf("vigia_%s_amd64.deb", version);
}

/* What installs a package: install-update as root, by pkexec. It lies beside the program, in
 * <prefix>/libexec/vigia, or in build/libexec/vigia while Vigia runs from the build folder.
 * version is the one offered, as the package's Version field writes it: nothing else is
 * installed. */
char** installCommand(const char* deb, const char* version, const char* sigBase64)
{
	char* exe = g_file_read_link("/proc/self/exe", NULL);
	char* bin = exe ? g_path_get_dirname(exe) : g_strdup("/usr/bin");
	char** argv = g_new0(char*, 6);

	argv[0] = g_strdup("pkexec");
	argv[1] = g_canonicalize_filename("../libexec/vigia/install-update", bin);
	argv[2] = g_strdup(deb);
	argv[3] = g_strdup(version);
	argv[4] = g_strstrip(g_strdup(sigBase64));
	g_free(bin);
	g_free(exe);
	return argv;
}

/* ------------------------------------------------------------------ the update */

static char* pendingFile(void)
{
	return g_build_filename(gConfigDir, "update-pending.txt", NULL);
}

gboolean updateJustInstalled(void)
{
	char* pf = pendingFile();
	gboolean yes = g_file_test(pf, G_FILE_TEST_EXISTS);
	g_free(pf);
	return yes;
}

typedef struct {
	char* version;
	char* debUrl;
	char* sigUrl;
	char* page;
	char* dir;                          /* a private folder for the package */
	char* deb;
	char* sig;
	char* error;
	gboolean closed;                    /* the documents with changes were closed for it */
} Install;

static void installFree(Install* in)
{
	if (in->deb) g_unlink(in->deb);
	if (in->dir) g_rmdir(in->dir);
	g_free(in->version); g_free(in->debUrl); g_free(in->sigUrl); g_free(in->page);
	g_free(in->dir); g_free(in->deb); g_free(in->sig); g_free(in->error);
	g_free(in);
}

static void installFailed(Install* in, const char* why)
{
	char* msg = TR(S_UPDATE_FAILED, why);
	char* pf = pendingFile();
	g_unlink(pf);
	g_free(pf);
	gUpdating = FALSE;
	if (in->closed) docReopenStored();
	showMessage(msg);
	g_free(msg);
	installFree(in);
}

static void aptDone(GObject* src, GAsyncResult* res, gpointer data)
{
	Install* in = data;
	GSubprocess* p = G_SUBPROCESS(src);

	gboolean ended = g_subprocess_wait_finish(p, res, NULL);

	if (ended && g_subprocess_get_successful(p))
	{
		/* the new Vigia starts once this one has closed (main), with the same tabs */
		gRelaunch = TRUE;
		installFree(in);
		g_application_quit(G_APPLICATION(gApp));
	}
	else if (ended && g_subprocess_get_if_exited(p) && g_subprocess_get_exit_status(p) == PACKAGE_REFUSED)
		installFailed(in, T(S_UPDATE_BAD_SIGNATURE));
	/* pkexec's own: 126, the password window was dismissed; 127, the password was not accepted */
	else if (ended && g_subprocess_get_if_exited(p) && (g_subprocess_get_exit_status(p) == 126 || g_subprocess_get_exit_status(p) == 127))
		installFailed(in, T(S_UPDATE_NO_PASSWORD));
	else installFailed(in, "apt-get");
	g_object_unref(p);
}

/* docCloseAll has noted the tabs, so the new Vigia opens the same ones. */
static void runInstaller(gboolean closed, gpointer data)
{
	Install* in = data;
	GError* err = NULL;
	GSubprocess* p;
	char *pf, **argv;

	if (!closed) { gUpdating = FALSE; docReopenStored(); installFree(in); return; }   /* Cancel on a document with changes */
	in->closed = TRUE;
	pf = pendingFile();
	argv = installCommand(in->deb, in->version, in->sig);
	flash(T(S_UPDATE_CLOSING));
	/* the version it is going to install, so the Vigia that opens next can say whether it worked */
	if (g_mkdir_with_parents(gConfigDir, 0700) == 0) g_file_set_contents(pf, in->version, -1, NULL);
	g_free(pf);
	/* the package may still change here, while the password is asked for: install-update checks
	 * its own copy as root and refuses it then (PACKAGE_REFUSED) */
	p = g_subprocess_newv((const char* const*)argv, G_SUBPROCESS_FLAGS_STDOUT_SILENCE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, &err);
	g_strfreev(argv);
	if (!p) { installFailed(in, err->message); g_error_free(err); return; }
	g_subprocess_wait_async(p, NULL, aptDone, in);
}

static gboolean showProgress(gpointer note)
{
	flash(note);
	g_free(note);
	return G_SOURCE_REMOVE;
}

/* From the worker thread: the note goes to the window's thread. */
static void progress(int pct, gpointer data)
{
	Install* in = data;
	char* n = pct >= 0 ? g_strdup_printf("%d %%", pct) : g_strdup("");   /* not itos: its buffers are the window's thread's */
	g_idle_add(showProgress, TR(S_UPDATE_DOWNLOADING, in->version, n));
	g_free(n);
}

static void downloadPackage(GTask* task, gpointer src, gpointer data, GCancellable* c)
{
	Install* in = data;
	GError* err = NULL;
	GBytes* sig;

	(void)src; (void)c;
	/* the signature first: without a valid one, nothing is installed */
	if (!(sig = netGet(in->sigUrl, &err))) { in->error = g_strdup(err->message); g_error_free(err); }
	else
	{
		in->sig = g_strndup(g_bytes_get_data(sig, NULL), g_bytes_get_size(sig));
		g_bytes_unref(sig);
		if (!netDownload(in->debUrl, in->deb, progress, in, &err)) { in->error = g_strdup(err->message); g_error_free(err); }
		else if (!fileSigned(in->deb, in->version, in->sig)) in->error = g_strdup(T(S_UPDATE_BAD_SIGNATURE));
	}
	g_task_return_boolean(task, TRUE);
}

static void packageReady(GObject* src, GAsyncResult* res, gpointer data)
{
	Install* in = data;

	(void)src; (void)res;
	if (in->error) { char* e = g_strdup(in->error); installFailed(in, e); g_free(e); return; }
	docCloseAll(runInstaller, in);      /* every document saved or asked about first */
}

static void onNewVersion(int choice, gpointer data)
{
	Install* in = data;
	GTask* t;

	if (choice == 1) openUri(in->page ? in->page : "https://" VIGIA_REPO_STR "/releases/latest");
	if (choice != 2 || !in->debUrl) { gUpdating = FALSE; installFree(in); return; }
	in->dir = g_dir_make_tmp("vigia-update-XXXXXX", NULL);
	if (!in->dir) { installFailed(in, g_strerror(errno)); return; }
	{
		char* name = debAssetName(in->version);
		in->deb = g_build_filename(in->dir, name, NULL);
		g_free(name);
	}
	t = g_task_new(NULL, NULL, packageReady, in);
	g_task_set_task_data(t, in, NULL);
	g_task_run_in_thread(t, downloadPackage);
	g_object_unref(t);
}

typedef struct { gboolean interactive; Release* r; char* error; } Check;

static void askGitHub(GTask* task, gpointer src, gpointer data, GCancellable* c)
{
	Check* ch = data;
	GError* err = NULL;

	(void)src; (void)c;
	ch->r = releaseLatest(VIGIA_REPO, &err);
	if (!ch->r) { ch->error = g_strdup(err->message); g_error_free(err); }
	g_task_return_boolean(task, TRUE);
}

static void checked(GObject* src, GAsyncResult* res, gpointer data)
{
	Check* ch = data;
	Release* r = ch->r;

	(void)src; (void)res;
	if (!r || !versionNewer(r->tag, VIGIA_VERSION_STR))
	{
		char* m = !ch->interactive ? NULL : r ? TR(S_UP_TO_DATE, VIGIA_VERSION_STR) : TR(S_UPDATE_ERROR, ch->error);
		gUpdating = FALSE;
		if (m) showMessage(m);
		g_free(m);
	}
	else
	{
		Install* in = g_new0(Install, 1);
		const char* tag = r->tag[0] == 'v' || r->tag[0] == 'V' ? r->tag + 1 : r->tag;
		char* deb = debAssetName(tag);
		char* sig = g_strconcat(deb, ".sigv2", NULL);

		in->version = g_strdup(tag);
		if (releaseAsset(r, deb) && releaseAsset(r, sig))
		{
			in->debUrl = g_strdup(releaseAsset(r, deb));
			in->sigUrl = g_strdup(releaseAsset(r, sig));
		}
		in->page = g_strdup(r->page);
		g_free(deb);
		g_free(sig);
		showNewVersion(in->version, in->debUrl != NULL, onNewVersion, in);
	}
	releaseFree(r);
	g_free(ch->error);
	g_free(ch);
}

void updateCheck(gboolean interactive)
{
	Check* ch;
	GTask* t;
	gint64 now = g_get_real_time() / G_USEC_PER_SEC;

	if (gUpdating) return;              /* a double click, or a click during the daily check */
	if (!interactive && (!gSet.checkUpdates || (now - gSet.lastCheck < DAY && gSet.lastCheck <= now))) return;
	gUpdating = TRUE;
	gSet.lastCheck = now;               /* even without network: one try a day */
	saveSettings();
	ch = g_new0(Check, 1);
	ch->interactive = interactive;
	t = g_task_new(NULL, NULL, checked, ch);
	g_task_set_task_data(t, ch, NULL);
	g_task_run_in_thread(t, askGitHub);
	g_object_unref(t);
}

/* The Vigia started after an update says whether the version it was going to install runs now. */
static void afterUpdate(void)
{
	char* pf = pendingFile();
	char* want = NULL;

	if (g_file_get_contents(pf, &want, NULL, NULL))
	{
		g_strstrip(want);
		g_unlink(pf);
		if (versionValid(want))
		{
			char* m;
			if (versionCmp(VIGIA_VERSION_STR, want) >= 0) { m = TR(S_UPDATED_TO, VIGIA_VERSION_STR); flash(m); }
			else { m = TR(S_UPDATE_FAILED, want); showMessage(m); }
			g_free(m);
		}
		g_free(want);
	}
	g_free(pf);
}

gboolean updateRelaunch(void)
{
	char* vigia;

	if (!gRelaunch) return FALSE;
	vigia = g_find_program_in_path("vigia");
	if (vigia && gProfile) execl(vigia, vigia, "--profile", gProfile, (char*)NULL);
	else if (vigia) execl(vigia, vigia, (char*)NULL);
	g_free(vigia);
	return TRUE;
}

static gboolean daily(gpointer data)
{
	(void)data;
	if (gtk_widget_get_visible(GTK_WIDGET(gWin))) updateCheck(FALSE);
	return G_SOURCE_REMOVE;
}

/* A little after the start: the result of an update that just ran, then the daily check. */
void updateInit(void)
{
	afterUpdate();
	g_timeout_add_seconds(10, daily, NULL);
}
