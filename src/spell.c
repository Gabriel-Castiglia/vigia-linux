/**
  spell.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: November 30, 2026
  SPDX-License-Identifier: GPL-2.0-only

  Spell check through Enchant, with the dictionaries the system has (hunspell-en-us, hunspell-es
  and any other). Several languages are checked at once: a word is right when any of them knows
  it, so a text that mixes English and Spanish is marked only where it is wrong. Japanese is never
  marked (there is no Japanese spelling dictionary). "Ignore" lasts until Vigia closes; "Add to
  dictionary" keeps the word in the settings of this profile. The editor page asks for the words
  it shows (the "spell" message) and marks the ones returned.
**/

#include "vigia.h"

#include <enchant.h>
#include <glib/gstdio.h>

static EnchantBroker* gBroker;
static GPtrArray* gDicts;               /* EnchantDict* of the chosen languages */
static GHashTable* gIgnored;

/* Words with kana or kanji belong to Japanese text, which no dictionary checks. */
static gboolean japanese(const char* w)
{
	for (const char* p = w; *p; p = g_utf8_next_char(p))
	{
		gunichar c = g_utf8_get_char(p);
		if ((c >= 0x3040 && c <= 0x30FF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xFF00 && c <= 0xFFEF)) return TRUE;
	}
	return FALSE;
}

static void collectTag(const char* tag, const char* name, const char* desc, const char* file, void* data)
{
	GPtrArray* tags = data;
	(void)name; (void)desc; (void)file;
	if (!listHas(tags, tag)) g_ptr_array_add(tags, g_strdup(tag));
}

/* g_ptr_array_sort hands over pointers to the elements, not the elements */
static int byTag(gconstpointer a, gconstpointer b)
{
	return g_strcmp0(*(const char* const*)a, *(const char* const*)b);
}

GPtrArray* spellDictionaries(void)
{
	GPtrArray* tags = listNew();
	if (gBroker) enchant_broker_list_dicts(gBroker, collectTag, tags);
	g_ptr_array_sort(tags, byTag);
	return tags;
}

/* "en" and "es" (the first-run choice) become the dictionary the system has for them. */
static char* resolveTag(const char* tag, GPtrArray* have)
{
	static const char* const PREFER[][4] = { { "en", "en_US", "en_GB", "en_AU" }, { "es", "es_ES", "es_MX", "es_AR" } };
	if (listHas(have, tag)) return g_strdup(tag);
	for (unsigned i = 0; i < G_N_ELEMENTS(PREFER); i++)
		if (!strcmp(tag, PREFER[i][0]))
		{
			for (int j = 1; j < 4; j++)
				if (listHas(have, PREFER[i][j])) return g_strdup(PREFER[i][j]);
			for (guint j = 0; j < have->len; j++)
				if (g_str_has_prefix(have->pdata[j], tag) && ((char*)have->pdata[j])[2] == '_') return g_strdup(have->pdata[j]);
		}
	return NULL;
}

void spellReload(void)
{
	GPtrArray* have = spellDictionaries();
	gboolean changed = FALSE;

	if (gDicts)
		for (guint i = 0; i < gDicts->len; i++) enchant_broker_free_dict(gBroker, gDicts->pdata[i]);
	if (gDicts) g_ptr_array_set_size(gDicts, 0);
	else gDicts = g_ptr_array_new();
	for (guint i = 0; i < gSet.spellLangs->len; i++)
	{
		const char* tag = gSet.spellLangs->pdata[i];
		char* real;
		EnchantDict* d;
		if (!strcmp(tag, "ja")) continue;
		real = resolveTag(tag, have);
		if (real && strcmp(real, tag) && !listHas(gSet.spellLangs, real))
		{
			g_free(gSet.spellLangs->pdata[i]);
			gSet.spellLangs->pdata[i] = g_strdup(real);
			changed = TRUE;
		}
		if (real && (d = enchant_broker_request_dict(gBroker, real))) g_ptr_array_add(gDicts, d);
		g_free(real);
	}
	if (changed) saveSettings();
	g_ptr_array_unref(have);
}

void spellInit(void)
{
	gBroker = enchant_broker_init();
	gIgnored = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	spellReload();
}

static gboolean known(const char* w)
{
	if (!*w || japanese(w) || g_hash_table_contains(gIgnored, w) || listHas(gSet.spellWords, w) || !gDicts->len) return TRUE;
	for (guint i = 0; i < gDicts->len; i++)
		if (enchant_dict_check(gDicts->pdata[i], w, -1) == 0) return TRUE;
	/* a dictionary that does not list the typographic apostrophe knows the word with the straight one */
	if (strstr(w, "\xE2\x80\x99"))
	{
		GString* s = g_string_new(w);
		gboolean ok = FALSE;
		g_string_replace(s, "\xE2\x80\x99", "'", 0);
		for (guint i = 0; i < gDicts->len && !ok; i++) ok = enchant_dict_check(gDicts->pdata[i], s->str, -1) == 0;
		g_string_free(s, TRUE);
		return ok;
	}
	return FALSE;
}

GPtrArray* spellBad(JsonArray* words)
{
	GPtrArray* bad = g_ptr_array_new();
	for (guint i = 0; i < json_array_get_length(words); i++)
	{
		const char* w = json_array_get_string_element(words, i);
		if (w && !known(w)) g_ptr_array_add(bad, (gpointer)w);
	}
	return bad;
}

char** spellSuggest(const char* word)
{
	GPtrArray* out = listNew();
	for (guint i = 0; gDicts && i < gDicts->len && out->len < 8; i++)
	{
		size_t n = 0;
		char** s = enchant_dict_suggest(gDicts->pdata[i], word, -1, &n);
		for (size_t j = 0; j < n && out->len < 8; j++)
			if (!listHas(out, s[j])) g_ptr_array_add(out, g_strdup(s[j]));
		if (s) enchant_dict_free_string_list(gDicts->pdata[i], s);
	}
	g_ptr_array_add(out, NULL);
	return (char**)g_ptr_array_free(out, FALSE);
}

void spellIgnore(const char* word)
{
	g_hash_table_add(gIgnored, g_strdup(word));
}

void spellAddWord(const char* word)
{
	if (!listHas(gSet.spellWords, word)) g_ptr_array_add(gSet.spellWords, g_strdup(word));
	saveSettings();
}

/* Another Hunspell dictionary: the .dic and the .aff beside it go to the folder where Enchant
 * looks for the user's own dictionaries (~/.config/enchant/hunspell). */
gboolean spellInstallDictionary(const char* dic, GError** error)
{
	gboolean named = g_str_has_suffix(dic, ".dic");
	char* stem = named ? g_strndup(dic, strlen(dic) - 4) : g_strdup(dic);
	char* aff = g_strconcat(stem, ".aff", NULL);
	char* dir = g_build_filename(g_get_user_config_dir(), "enchant", "hunspell", NULL);
	char* base = g_path_get_basename(stem);
	gboolean ok = FALSE;

	if (!named || !g_file_test(aff, G_FILE_TEST_IS_REGULAR))
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "%s", aff);
	else if (g_mkdir_with_parents(dir, 0755) == 0)
	{
		const char* ext[] = { ".dic", ".aff" };
		ok = TRUE;
		for (int i = 0; i < 2 && ok; i++)
		{
			char* from = g_strconcat(stem, ext[i], NULL);
			char* name = g_strconcat(base, ext[i], NULL);
			char* to = g_build_filename(dir, name, NULL);
			GFile *a = g_file_new_for_path(from), *b = g_file_new_for_path(to);
			ok = g_file_copy(a, b, G_FILE_COPY_OVERWRITE, NULL, NULL, NULL, error);
			g_object_unref(a); g_object_unref(b);
			g_free(from); g_free(name); g_free(to);
		}
	}
	if (ok)
	{
		/* a new broker sees the new dictionary */
		if (gDicts) for (guint i = 0; i < gDicts->len; i++) enchant_broker_free_dict(gBroker, gDicts->pdata[i]);
		if (gDicts) g_ptr_array_set_size(gDicts, 0);
		enchant_broker_free(gBroker);
		gBroker = enchant_broker_init();
		if (!listHas(gSet.spellLangs, base)) g_ptr_array_add(gSet.spellLangs, g_strdup(base));
		saveSettings();
		spellReload();
	}
	g_free(stem); g_free(aff); g_free(dir); g_free(base);
	return ok;
}

/* "en_US" -> "English (en_US)"; a language the interface has no name for keeps its tag. */
char* spellLangName(const char* tag)
{
	if (!strcmp(tag, "ja")) return g_strdup(T(S_SPELL_LANG_JA));
	if (g_str_has_prefix(tag, "en")) return g_strdup_printf("%s (%s)", T(S_SPELL_LANG_EN), tag);
	if (g_str_has_prefix(tag, "es")) return g_strdup_printf("%s (%s)", T(S_SPELL_LANG_ES), tag);
	return g_strdup(tag);
}
