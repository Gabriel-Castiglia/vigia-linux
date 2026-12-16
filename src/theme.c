/**
  theme.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Light, dark or as the system, and the twelve theme colours: the style sheet of
  the window built from them, whether the desktop prefers dark (followed while Vigia is open), and
  the spyglass on a tile of the chosen colour.
**/

#include "vigia.h"
#include "icon_svg.h"                   /* ICON_SVG: assets/icon.svg, made by the Makefile */

#define RGB(r, g, b) (((unsigned)(r) << 16) | ((unsigned)(g) << 8) | (unsigned)(b))
#define R_(c) (((c) >> 16) & 0xFF)
#define G_(c) (((c) >> 8) & 0xFF)
#define B_(c) ((c) & 0xFF)

/* key (kept in the settings), name, the deeper tone (light window, under white text) and the
 * brighter one (highlights on a dark window) */
const Accent ACCENTS[ACCENT_COUNT] = {
	{ "gold",   S_COLOUR_GOLD,   0x9A6F00, 0xE2B84C },
	{ "purple", S_COLOUR_PURPLE, 0x5B2A86, 0xB392E0 },
	{ "sky",    S_COLOUR_SKY,    0x1A8CD8, 0x5CB8F0 },   /* the default */
	{ "ember",  S_COLOUR_EMBER,  0xD9652F, 0xF08A5D },
	{ "red",    S_COLOUR_RED,    0xC8102E, 0xF2545B },
	{ "yellow", S_COLOUR_YELLOW, 0xB88A00, 0xF5C842 },
	{ "green",  S_COLOUR_GREEN,  0x1E8A43, 0x4CC27A },
	{ "teal",   S_COLOUR_TEAL,   0x00796B, 0x4DB6AC },
	{ "blue",   S_COLOUR_BLUE,   0x1F5FD1, 0x6E9BFF },
	{ "pink",   S_COLOUR_PINK,   0xC2185B, 0xF06292 },
	{ "black",  S_COLOUR_BLACK,  0x1D1D1F, 0xC7C7CC },
	{ "white",  S_COLOUR_WHITE,  0x8E8E93, 0xF5F5F7 },
};

int gDark;
void (*themeChanged)(void);

static int gSystemDark;
static GtkCssProvider* gCss;

int accentDefault(void)
{
	return 2;
}

int accentFromKey(const char* key)
{
	for (int i = 0; key && i < ACCENT_COUNT; i++)
		if (!strcmp(key, ACCENTS[i].key)) return i;
	return accentDefault();
}

/* ------------------------------------------------------------------ colours */

static unsigned mix(unsigned a, unsigned b, double t)
{
	return RGB(R_(a) + (R_(b) - (double)R_(a)) * t + 0.5,
	           G_(a) + (G_(b) - (double)G_(a)) * t + 0.5,
	           B_(a) + (B_(b) - (double)B_(a)) * t + 0.5);
}

/* Relative luminance, 0 (black) to 1 (white). */
static double luminance(unsigned c)
{
	return (0.2126 * R_(c) + 0.7152 * G_(c) + 0.0722 * B_(c)) / 255.0;
}

static void hex(char* out, unsigned c)
{
	snprintf(out, 8, "#%02x%02x%02x", R_(c), G_(c), B_(c));
}

/* ------------------------------------------------------------------ the system's choice */

/* The desktop's light or dark preference, through the settings portal that GNOME, KDE,
 * Cinnamon and the other desktops provide, on Wayland and X11 alike (1 = prefer dark). */
static int readPortalDark(GDBusProxy* proxy, int* known)
{
	GVariant* r;
	GVariant* v = NULL;
	int dark = 0;

	*known = 0;
	if (!proxy) return 0;
	r = g_dbus_proxy_call_sync(proxy, "ReadOne", g_variant_new("(ss)", "org.freedesktop.appearance", "color-scheme"),
	                           G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
	if (r) g_variant_get(r, "(v)", &v);
	else
	{
		/* older portals have only Read, which wraps the value once more */
		r = g_dbus_proxy_call_sync(proxy, "Read", g_variant_new("(ss)", "org.freedesktop.appearance", "color-scheme"),
		                           G_DBUS_CALL_FLAGS_NONE, 500, NULL, NULL);
		if (r)
		{
			GVariant* outer = NULL;
			g_variant_get(r, "(v)", &outer);
			if (outer && g_variant_is_of_type(outer, G_VARIANT_TYPE_VARIANT)) v = g_variant_get_variant(outer);
			else if (outer) v = g_variant_ref(outer);
			if (outer) g_variant_unref(outer);
		}
	}
	if (v && g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32))
	{
		dark = g_variant_get_uint32(v) == 1;
		*known = 1;
	}
	if (v) g_variant_unref(v);
	if (r) g_variant_unref(r);
	return dark;
}

/* Without a portal, a GTK theme whose name says "dark" counts as dark. */
static int themeNameDark(void)
{
	char* name = NULL;
	char* low;
	int dark;

	g_object_get(gtk_settings_get_default(), "gtk-theme-name", &name, NULL);
	low = name ? g_ascii_strdown(name, -1) : NULL;
	dark = low && g_strrstr(low, "dark");
	g_free(low);
	g_free(name);
	return dark;
}

static void systemChanged(int dark)
{
	if (dark == gSystemDark) return;
	gSystemDark = dark;
	if (gSet.theme != THEME_SYSTEM) return;
	refreshTheme();
	if (themeChanged) themeChanged();
}

static void onThemeName(GObject* o, GParamSpec* p, gpointer data)
{
	(void)o; (void)p; (void)data;
	systemChanged(themeNameDark());
}

static void onPortalSignal(GDBusProxy* proxy, const char* sender, const char* signal, GVariant* params, gpointer data)
{
	const char *ns, *key;
	GVariant* v;

	(void)proxy; (void)sender; (void)data;
	if (strcmp(signal, "SettingChanged")) return;
	g_variant_get(params, "(&s&sv)", &ns, &key, &v);
	if (!strcmp(ns, "org.freedesktop.appearance") && !strcmp(key, "color-scheme") && g_variant_is_of_type(v, G_VARIANT_TYPE_UINT32))
		systemChanged(g_variant_get_uint32(v) == 1);
	g_variant_unref(v);
}

void themeInit(void)
{
	GDBusProxy* proxy = g_dbus_proxy_new_for_bus_sync(G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES, NULL,
	                                                  "org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
	                                                  "org.freedesktop.portal.Settings", NULL, NULL);
	int known;

	gSystemDark = readPortalDark(proxy, &known);
	if (!known)
	{
		gSystemDark = themeNameDark();
		g_signal_connect(gtk_settings_get_default(), "notify::gtk-theme-name", G_CALLBACK(onThemeName), NULL);
	}
	if (proxy) g_signal_connect(proxy, "g-signal", G_CALLBACK(onPortalSignal), NULL);   /* kept for the whole run */
}

/* ------------------------------------------------------------------ style sheet */

static void buildCss(void)
{
	const Accent* a = &ACCENTS[gSet.accent];
	unsigned page = gDark ? RGB(0x0d,0x11,0x17) : RGB(0xFF,0xFF,0xFF);   /* GitHub's page, under the editor */
	unsigned chrome = gDark ? RGB(0x20,0x20,0x20) : RGB(0xF3,0xF3,0xF3);
	unsigned side = gDark ? RGB(0x1A,0x1A,0x1A) : RGB(0xF8,0xF8,0xF8);
	unsigned border = gDark ? RGB(0x3A,0x3A,0x3A) : RGB(0xDD,0xDD,0xDD);
	unsigned text = gDark ? RGB(0xF2,0xF2,0xF2) : RGB(0x1B,0x1B,0x1B);
	unsigned hint = gDark ? RGB(0xA8,0xA8,0xA8) : RGB(0x5F,0x5F,0x5F);
	unsigned err = gDark ? RGB(0xFF,0x99,0xA4) : RGB(0xC4,0x2B,0x1C);
	unsigned accent = gDark ? a->bright : a->deep;
	unsigned onDeep = luminance(a->deep) > 0.6 ? RGB(0x11,0x11,0x11) : RGB(0xFF,0xFF,0xFF);
	unsigned soft = mix(side, accent, gDark ? 0.28 : 0.16);
	unsigned hover = mix(a->deep, gDark ? RGB(255,255,255) : RGB(0,0,0), 0.10);
	char cPage[8], cChrome[8], cSide[8], cBorder[8], cText[8], cHint[8], cErr[8], cAcc[8], cDeep[8], cOn[8], cSoft[8], cHover[8];
	GString* css = g_string_new(NULL);

	hex(cPage, page); hex(cChrome, chrome); hex(cSide, side); hex(cBorder, border); hex(cText, text);
	hex(cHint, hint); hex(cErr, err); hex(cAcc, accent); hex(cDeep, a->deep); hex(cOn, onDeep);
	hex(cSoft, soft); hex(cHover, hover);

	g_string_append_printf(css,
		"window.vigia, window.vigia-dialog { background: %s; color: %s; }\n"
		".vigia .toolbar { background: %s; border-bottom: 1px solid %s; padding: 3px 6px; }\n"
		".vigia .toolbar button { min-width: 28px; min-height: 26px; padding: 2px 5px; }\n"
		".vigia .statusbar { background: %s; border-top: 1px solid %s; padding: 1px 8px; font-size: 9pt; color: %s; }\n"
		".vigia .pane { background: %s; }\n"
		".vigia .pane-title { font-size: 8pt; font-weight: 700; color: %s; letter-spacing: 1px; margin: 6px 8px 2px 8px; }\n"
		".vigia .pane-hint { color: %s; margin: 8px; }\n"
		".vigia .pane listview, .vigia .pane list { background: transparent; }\n"
		".vigia .pane row:selected { background: %s; color: %s; }\n"
		".vigia .fav-star { color: %s; }\n"
		".vigia .missing { color: %s; }\n"
		".vigia .passing { font-style: italic; }\n"
		".vigia notebook > header { background: %s; }\n"
		".vigia notebook > header tab:checked { box-shadow: inset 0 -3px %s; }\n"
		".vigia .editor-host { background: %s; }\n"
		".vigia .findbar { background: %s; border-bottom: 1px solid %s; padding: 3px 6px; }\n"
		".vigia .segment button:checked, button.accent-button { background: %s; color: %s; }\n"
		"button.accent-button { border-radius: 6px; padding: 5px 16px; border: none; box-shadow: none; }\n"
		"button.accent-button:hover { background: %s; }\n"
		".vigia-dialog label.app-title { font-size: 20pt; font-weight: 700; }\n"
		".vigia-dialog label.heading { font-weight: 700; }\n"
		".vigia-dialog label.hint { color: %s; }\n"
		".vigia-dialog a, .vigia-dialog link { color: %s; }\n"
		".vigia-dialog checkbutton check:checked, .vigia-dialog checkbutton radio:checked { background: %s; color: %s; border-color: %s; }\n"
		"button.swatch { border-radius: 999px; min-width: 34px; min-height: 34px; padding: 0; border: 2px solid %s; }\n"
		"button.swatch.current { border: 3px solid %s; }\n"
		"button.layout { padding: 4px; }\n"
		"button.layout.current { box-shadow: inset 0 0 0 2px %s; }\n",
		cChrome, cText,
		cChrome, cBorder,
		cChrome, cBorder, cHint,
		cSide,
		cAcc,
		cHint,
		cSoft, cText,
		cAcc,
		cErr,
		cChrome,
		cAcc,
		cPage,
		cChrome, cBorder,
		cDeep, cOn,
		cHover,
		cHint,
		cAcc,
		cDeep, cOn, cDeep,
		cBorder, cText,
		cAcc);

	/* the colour tiles of the theme window */
	for (int i = 0; i < ACCENT_COUNT; i++)
	{
		char c[8];
		hex(c, gDark ? ACCENTS[i].bright : ACCENTS[i].deep);
		g_string_append_printf(css, "button.swatch.swatch-%d { background: %s; }\n", i, c);
	}
	if (!gCss)
	{
		gCss = gtk_css_provider_new();
		gtk_style_context_add_provider_for_display(gdk_display_get_default(), GTK_STYLE_PROVIDER(gCss),
		                                           GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	}
	gtk_css_provider_load_from_string(gCss, css->str);
	g_string_free(css, TRUE);
}

void refreshTheme(void)
{
	gDark = gSet.theme == THEME_DARK || (gSet.theme == THEME_SYSTEM && gSystemDark);
	/* menus, popovers and file dialogs follow the same choice */
	g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme", gDark, NULL);
	buildCss();
}

/* ------------------------------------------------------------------ the icon, in the colour */

/* The drawing has a sky-blue tile (#3FA9E6, halfway between the deep and the bright sky) and
 * a lens half a step towards white (#9FD4F3); both follow the chosen colour the same way. */
GdkTexture* iconTexture(int accent, int size)
{
	unsigned tile = mix(ACCENTS[accent].deep, ACCENTS[accent].bright, 0.5);
	char cTile[8], cRay[8], *svg, *at;
	GdkPixbufLoader* ld;
	GdkTexture* tex = NULL;

	hex(cTile, tile);
	hex(cRay, mix(tile, RGB(255,255,255), 0.5));
	svg = g_strdup(ICON_SVG);
	for (at = strstr(svg, "#3FA9E6"); at; at = strstr(at + 7, "#3FA9E6")) memcpy(at, cTile, 7);
	for (at = strstr(svg, "#9FD4F3"); at; at = strstr(at + 7, "#9FD4F3")) memcpy(at, cRay, 7);

	ld = gdk_pixbuf_loader_new_with_type("svg", NULL);
	if (ld)
	{
		GBytes* bytes;

		gdk_pixbuf_loader_set_size(ld, size, size);
		bytes = g_bytes_new_take(svg, strlen(svg));
		svg = NULL;
		if (gdk_pixbuf_loader_write_bytes(ld, bytes, NULL) && gdk_pixbuf_loader_close(ld, NULL))
		{
			GdkPixbuf* pb = gdk_pixbuf_loader_get_pixbuf(ld);
			if (pb) tex = gdk_texture_new_for_pixbuf(pb);
		}
		else gdk_pixbuf_loader_close(ld, NULL);
		g_bytes_unref(bytes);
		g_object_unref(ld);
	}
	g_free(svg);
	return tex;
}
