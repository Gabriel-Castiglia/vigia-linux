/**
  web.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The editor page in WebKitGTK, kept safe:
  - the page comes from vigia-app://app/ (the program's web folder, nothing else is served) and
    its Content Security Policy runs only the program's own scripts: a <script> written in a
    document never runs, and the HTML of a document is cleaned (DOMPurify) before it is shown;
  - the document's pictures come from vigia-doc://doc/<path>, served only when the document may
    reach the file (its folder, the Files panel's folders it is in) or when it is a picture;
  - the page never navigates: a link opens only web pages, e-mail, Markdown files (in a tab),
    pictures and PDFs (in their viewer); any other file is shown in the file manager, never run;
  - no new windows, no permissions (camera, location, notifications), no developer tools, no
    WebAudio or WebGL, and an ephemeral network session: nothing is kept on disk by WebKit.
  The page talks to the program through one message handler ("vigia"); a small script gives it the
  bridge it expects (window.chrome.webview.postMessage).
**/

#include "vigia.h"

#define APP_ORIGIN  "vigia-app://app"

static WebKitWebContext* gCtx;
static WebKitNetworkSession* gSession;
static WebKitUserScript* gBridge;

/* ------------------------------------------------------------------ the two schemes */

static void finishBytes(WebKitURISchemeRequest* req, GBytes* bytes, const char* mime)
{
	GInputStream* in = g_memory_input_stream_new_from_bytes(bytes);
	WebKitURISchemeResponse* res = webkit_uri_scheme_response_new(in, g_bytes_get_size(bytes));
	SoupMessageHeaders* h = soup_message_headers_new(SOUP_MESSAGE_HEADERS_RESPONSE);

	soup_message_headers_append(h, "Cache-Control", "no-cache");
	webkit_uri_scheme_response_set_content_type(res, mime);
	webkit_uri_scheme_response_set_http_headers(res, h);
	webkit_uri_scheme_request_finish_with_response(req, res);
	g_object_unref(res);
	g_object_unref(in);
}

static void notFound(WebKitURISchemeRequest* req)
{
	GError* e = g_error_new_literal(G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "not found");
	webkit_uri_scheme_request_finish_error(req, e);
	g_error_free(e);
}

static void serveFile(WebKitURISchemeRequest* req, const char* path)
{
	char* data;
	gsize len;

	if (g_file_test(path, G_FILE_TEST_IS_REGULAR) && g_file_get_contents(path, &data, &len, NULL))
	{
		GBytes* b = g_bytes_new_take(data, len);
		finishBytes(req, b, mimeFor(path));
		g_bytes_unref(b);
	}
	else notFound(req);
}

/* vigia-app://app/<file>: only files of the web folder. */
static void onAppRequest(WebKitURISchemeRequest* req, gpointer data)
{
	const char* uri = webkit_uri_scheme_request_get_uri(req);
	char* rel = g_uri_unescape_string(webkit_uri_scheme_request_get_path(req), NULL);
	char* full = rel ? g_canonicalize_filename(rel + (rel[0] == '/'), gWebDir) : NULL;

	(void)data;
	if (full && g_str_has_prefix(uri, APP_ORIGIN "/") && pathInside(full, gWebDir) && strcmp(full, gWebDir)) serveFile(req, full);
	else notFound(req);
	g_free(full);
	g_free(rel);
}

/* vigia-doc://doc/<path>: what the requesting tab's document may reach, and pictures. */
static void onDocRequest(WebKitURISchemeRequest* req, gpointer data)
{
	WebKitWebView* v = webkit_uri_scheme_request_get_web_view(req);
	Doc* d = v ? g_object_get_data(G_OBJECT(v), "doc") : NULL;
	char* path = docPathFromUrl(webkit_uri_scheme_request_get_uri(req));

	(void)data;
	if (d && path && (isPicture(path) || mayReach(path, d->path, gSet.folders))) serveFile(req, path);
	else notFound(req);
	g_free(path);
}

void webInit(void)
{
	const char* bridge =
		"window.chrome = { webview: { postMessage: function (m) { window.webkit.messageHandlers.vigia.postMessage(m); } } };";

	gCtx = webkit_web_context_new();
	webkit_web_context_set_cache_model(gCtx, WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER);
	webkit_web_context_set_spell_checking_enabled(gCtx, FALSE);     /* the page asks spell.c instead */
	webkit_web_context_register_uri_scheme(gCtx, "vigia-app", onAppRequest, NULL, NULL);
	webkit_web_context_register_uri_scheme(gCtx, "vigia-doc", onDocRequest, NULL, NULL);
	gSession = webkit_network_session_new_ephemeral();
	gBridge = webkit_user_script_new(bridge, WEBKIT_USER_CONTENT_INJECT_TOP_FRAME, WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START, NULL, NULL);
}

/* ------------------------------------------------------------------ calls into the page */

GVariant* jsArgs(const char* types, ...)
{
	GVariantBuilder b;
	va_list ap;

	g_variant_builder_init(&b, G_VARIANT_TYPE("a{sv}"));
	va_start(ap, types);
	for (const char* t = types; *t; t++)
	{
		const char* name = va_arg(ap, const char*);
		GVariant* v;
		if (*t == 's') { const char* s = va_arg(ap, const char*); v = g_variant_new_string(s ? s : ""); }
		else if (*t == 'i') v = g_variant_new_int32(va_arg(ap, int));
		else if (*t == 'b') v = g_variant_new_int32(va_arg(ap, int) ? 1 : 0);   /* WebKit refuses booleans: 1 or 0 */
		else v = g_variant_new_double(va_arg(ap, double));
		g_variant_builder_add(&b, "{sv}", name, v);
	}
	va_end(ap);
	return g_variant_builder_end(&b);
}

typedef struct { JsDone done; gpointer data; WebKitWebView* view; } JsCall;

static void onJs(GObject* src, GAsyncResult* res, gpointer data)
{
	JsCall* c = data;
	GError* e = NULL;
	JSCValue* v = webkit_web_view_call_async_javascript_function_finish(WEBKIT_WEB_VIEW(src), res, &e);

	/* a tab closed meanwhile has no document any more: its answer is dropped */
	if (c->done && g_object_get_data(G_OBJECT(c->view), "doc")) c->done(v, c->data);
	if (e) g_error_free(e);
	if (v) g_object_unref(v);
	g_object_unref(c->view);
	g_free(c);
}

/* Runs "body" as an async function of the page, its arguments (jsArgs) as named variables; the
 * text of a document travels as a value, never pasted into the script. */
void js(Doc* d, const char* body, GVariant* args, JsDone done, gpointer data)
{
	JsCall* c;

	if (!d || !d->view) { if (args) g_variant_unref(g_variant_ref_sink(args)); return; }
	c = g_new0(JsCall, 1);
	c->done = done;
	c->data = data;
	c->view = g_object_ref(WEBKIT_WEB_VIEW(d->view));
	webkit_web_view_call_async_javascript_function(c->view, body, -1, args, NULL, NULL, NULL, onJs, c);
}

/* ------------------------------------------------------------------ links */

void openLink(Doc* d, const char* href)
{
	char* local;

	if (!href || !*href) return;
	if ((local = docPathFromUrl(href)))
	{
		/* a picture opens in its viewer from anywhere, as the page may show it; anything else
		 * only when the document may reach it, and a file that is not Markdown, a picture or a
		 * PDF is only shown in the file manager: a document never runs a program */
		if (isPicture(local) && g_file_test(local, G_FILE_TEST_IS_REGULAR)) launchFile(local);
		else if (d && mayReach(local, d->path, gSet.folders))
		{
			if (g_file_test(local, G_FILE_TEST_IS_DIR)) launchFile(local);
			else if (!g_file_test(local, G_FILE_TEST_EXISTS)) ;
			else if (isMarkdown(local)) docOpen(local, FALSE);
			else if (isViewable(local)) launchFile(local);
			else showInFolder(local);
		}
		g_free(local);
		return;
	}
	if (!g_ascii_strncasecmp(href, "http://", 7) || !g_ascii_strncasecmp(href, "https://", 8) || !g_ascii_strncasecmp(href, "mailto:", 7))
		openUri(href);
}

/* ------------------------------------------------------------------ the view */

static gboolean onPolicy(WebKitWebView* v, WebKitPolicyDecision* dec, WebKitPolicyDecisionType type, gpointer data)
{
	Doc* d = data;

	if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) return FALSE;
	{
		WebKitNavigationAction* a = webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(dec));
		const char* uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(a));

		/* the page itself, once; everything else is a link the user followed */
		if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && !g_object_get_data(G_OBJECT(v), "loaded")
		    && !strcmp(uri, APP_ORIGIN "/index.html"))
		{
			g_object_set_data(G_OBJECT(v), "loaded", GINT_TO_POINTER(1));
			webkit_policy_decision_use(dec);
			return TRUE;
		}
		webkit_policy_decision_ignore(dec);
		if (webkit_navigation_action_is_user_gesture(a)) openLink(d, uri);
		return TRUE;
	}
}

static gboolean onPermission(WebKitWebView* v, WebKitPermissionRequest* r, gpointer data)
{
	(void)v; (void)data;
	webkit_permission_request_deny(r);
	return TRUE;
}

/* The page's own menu keeps only the editing commands: no reload, back, open in a new window,
 * download or inspector. */
static gboolean onContextMenu(WebKitWebView* v, WebKitContextMenu* menu, WebKitHitTestResult* hit, gpointer data)
{
	static const WebKitContextMenuAction KEEP[] = {
		WEBKIT_CONTEXT_MENU_ACTION_CUT, WEBKIT_CONTEXT_MENU_ACTION_COPY, WEBKIT_CONTEXT_MENU_ACTION_PASTE,
		WEBKIT_CONTEXT_MENU_ACTION_PASTE_AS_PLAIN_TEXT, WEBKIT_CONTEXT_MENU_ACTION_DELETE,
		WEBKIT_CONTEXT_MENU_ACTION_SELECT_ALL, WEBKIT_CONTEXT_MENU_ACTION_COPY_LINK_TO_CLIPBOARD,
		WEBKIT_CONTEXT_MENU_ACTION_COPY_IMAGE_TO_CLIPBOARD, WEBKIT_CONTEXT_MENU_ACTION_INSERT_EMOJI,
	};
	GList* items = g_list_copy(webkit_context_menu_get_items(menu));
	gboolean any = FALSE;

	(void)v; (void)hit; (void)data;
	for (GList* l = items; l; l = l->next)
	{
		WebKitContextMenuAction a = webkit_context_menu_item_get_stock_action(l->data);
		gboolean keep = FALSE;
		for (unsigned i = 0; i < G_N_ELEMENTS(KEEP); i++) keep |= a == KEEP[i];
		if (keep) any = TRUE;
		else webkit_context_menu_remove(menu, l->data);
	}
	g_list_free(items);
	return !any;                        /* nothing left: no menu at all */
}

static void onMessage(WebKitUserContentManager* m, JSCValue* value, gpointer data)
{
	Doc* d = data;
	char* json = jsc_value_to_json(value, 0);
	JsonNode* n = json ? json_from_string(json, NULL) : NULL;

	(void)m;
	if (n && JSON_NODE_HOLDS_OBJECT(n) && d->view) docMessage(d, json_node_get_object(n));
	if (n) json_node_unref(n);
	g_free(json);
}

static void onCrashed(WebKitWebView* v, WebKitWebProcessTerminationReason why, gpointer data)
{
	Doc* d = data;
	gint64 now = g_get_monotonic_time();

	(void)why;
	/* the page is gone with whatever it held: the new one gets the draft or the file (doc.c) */
	docPageLost(d);
	d->lost = now - d->lostAt < 30 * G_USEC_PER_SEC ? d->lost + 1 : 1;
	d->lostAt = now;
	if (d->lost > 3) return;            /* a document that brings its page down every time is not loaded for ever */
	g_object_set_data(G_OBJECT(v), "loaded", NULL);
	webkit_web_view_load_uri(v, APP_ORIGIN "/index.html");
}

GtkWidget* webNew(Doc* d)
{
	WebKitUserContentManager* ucm = webkit_user_content_manager_new();
	WebKitSettings* s = webkit_settings_new();
	GtkWidget* v;

	webkit_settings_set_enable_developer_extras(s, FALSE);
	webkit_settings_set_javascript_can_open_windows_automatically(s, FALSE);
	webkit_settings_set_allow_file_access_from_file_urls(s, FALSE);
	webkit_settings_set_allow_universal_access_from_file_urls(s, FALSE);
	webkit_settings_set_enable_back_forward_navigation_gestures(s, FALSE);
	webkit_settings_set_enable_webaudio(s, FALSE);
	webkit_settings_set_enable_webgl(s, FALSE);
	webkit_settings_set_enable_site_specific_quirks(s, FALSE);
	webkit_settings_set_enable_write_console_messages_to_stdout(s, FALSE);
	webkit_settings_set_media_playback_requires_user_gesture(s, TRUE);
	webkit_settings_set_default_charset(s, "utf-8");

	webkit_user_content_manager_add_script(ucm, gBridge);
	webkit_user_content_manager_register_script_message_handler(ucm, "vigia", NULL);
	g_signal_connect(ucm, "script-message-received::vigia", G_CALLBACK(onMessage), d);

	v = g_object_new(WEBKIT_TYPE_WEB_VIEW, "web-context", gCtx, "network-session", gSession,
	                 "user-content-manager", ucm, "settings", s, NULL);
	g_object_unref(ucm);
	g_object_unref(s);
	g_object_set_data(G_OBJECT(v), "doc", d);
	g_signal_connect(v, "decide-policy", G_CALLBACK(onPolicy), d);
	g_signal_connect(v, "permission-request", G_CALLBACK(onPermission), d);
	g_signal_connect(v, "context-menu", G_CALLBACK(onContextMenu), d);
	g_signal_connect(v, "web-process-terminated", G_CALLBACK(onCrashed), d);
	webkit_web_view_set_zoom_level(WEBKIT_WEB_VIEW(v), gSet.zoom);
	gtk_widget_set_hexpand(v, TRUE);
	gtk_widget_set_vexpand(v, TRUE);
	webkit_web_view_load_uri(WEBKIT_WEB_VIEW(v), APP_ORIGIN "/index.html");
	return v;
}

void webPrint(Doc* d)
{
	WebKitPrintOperation* op = webkit_print_operation_new(WEBKIT_WEB_VIEW(d->view));
	webkit_print_operation_run_dialog(op, gWin);
	g_object_unref(op);
}
