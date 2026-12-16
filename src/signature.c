/**
  signature.c
  Vigia for Linux: write Markdown visually, see it like GitHub.

  Copyright (C) 2026 Gabriel Castiglia. Licensed under the GNU GPL, version 2 only.
  Date: December 13, 2026
  SPDX-License-Identifier: GPL-2.0-only

  The signature of a release package (the release's <package>.sigv2): ECDSA P-256 with SHA-256, by
  one of the two release keys, over the line "vigia-linux <version> <sha256 of the package>", so a
  signature is only good for that program, that version and those bytes. The line is made here, from
  the version offered and the package itself, never read from the release.
  Shared by Vigia, which checks a package as soon as it is downloaded (update.c), and by
  install-update, which checks it again as root on its own copy right before it is installed
  (install_update.c). Only GLib and GnuTLS: the helper links this file and nothing of the window.
**/

#include "vigia.h"

#include <gnutls/abstract.h>
#include <gnutls/crypto.h>
#include <gnutls/gnutls.h>

/* the public keys accepted for a release, either one: X||Y of a P-256 point, in base64 */
const char* const RELEASE_KEYS[2] = {
	"A6RpVoY34Wts4tIWkpmbD8BsdZrjb8GXnlS79HO90GfcAPr+dCWy96twq4qxdU8uWPDcJmgyp1UJIc2hLUbEiw==",
	"NE/n9pyImBDUa2NzbD1Yj1H8sVFtEyS4ohI5rWthYucqnl/jJLAin9GpIB6+HC0LCNDGPLx4CF8Crp77+6123g==",
};

/* An unsigned big-endian number as ASN.1 wants it: a leading zero when the top bit is set. */
static gnutls_datum_t positive(const guint8* p, unsigned n, guint8* buf)
{
	gnutls_datum_t d;
	unsigned off = p[0] & 0x80 ? 1 : 0;
	buf[0] = 0;
	memcpy(buf + off, p, n);
	d.data = buf;
	d.size = n + off;
	return d;
}

/* ECDSA P-256 with SHA-256; the signature is base64 of r||s (64 bytes), the key base64 of X||Y. */
gboolean signatureValid(const guint8* data, gsize len, const char* sigBase64, const char* keyBase64)
{
	gsize sl = 0, kl = 0;
	guint8 *sig = NULL, *key = NULL;
	guint8 bx[33], by[33], br[33], bs[33];
	gnutls_pubkey_t pk = NULL;
	gnutls_datum_t x, y, r, s, der = { NULL, 0 }, msg;
	gboolean ok = FALSE;
	char* clean;

	if (!data || !sigBase64 || !keyBase64) return FALSE;
	clean = g_strstrip(g_strdup(sigBase64));
	if (*clean) sig = g_base64_decode(clean, &sl);
	g_free(clean);
	key = g_base64_decode(keyBase64, &kl);
	if (sl != 64 || kl != 64) goto out;
	x = positive(key, 32, bx); y = positive(key + 32, 32, by);
	r = positive(sig, 32, br); s = positive(sig + 32, 32, bs);
	if (gnutls_pubkey_init(&pk) < 0) goto out;
	if (gnutls_pubkey_import_ecc_raw(pk, GNUTLS_ECC_CURVE_SECP256R1, &x, &y) < 0) goto out;
	if (gnutls_encode_rs_value(&der, &r, &s) < 0) goto out;
	msg.data = (unsigned char*)data;
	msg.size = len;
	ok = gnutls_pubkey_verify_data2(pk, GNUTLS_SIGN_ECDSA_SHA256, 0, &msg, &der) >= 0;
out:
	if (der.data) gnutls_free(der.data);
	if (pk) gnutls_pubkey_deinit(pk);
	g_free(sig);
	g_free(key);
	return ok;
}

gboolean releaseSigned(const guint8* data, gsize len, const char* sigBase64)
{
	for (unsigned i = 0; i < G_N_ELEMENTS(RELEASE_KEYS); i++)
		if (signatureValid(data, len, sigBase64, RELEASE_KEYS[i])) return TRUE;
	return FALSE;
}

/* What is signed of a package of that version: one line, with no line break at the end. */
char* releaseManifest(const guint8* data, gsize len, const char* version)
{
	char* hash = g_compute_checksum_for_data(G_CHECKSUM_SHA256, data, len);   /* lower case */
	char* line = g_strdup_printf("%s %s %s", RELEASE_ID, version, hash);
	g_free(hash);
	return line;
}

gboolean fileSigned(const char* path, const char* version, const char* sigBase64)
{
	char *data = NULL, *line;
	gsize len = 0;
	gboolean ok;

	if (!version || !g_file_get_contents(path, &data, &len, NULL)) return FALSE;
	line = releaseManifest((guint8*)data, len, version);
	ok = releaseSigned((guint8*)line, strlen(line), sigBase64);
	g_free(line);
	g_free(data);
	return ok;
}
