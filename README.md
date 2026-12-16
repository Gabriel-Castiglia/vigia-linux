<p align="center"><img src="assets/icon.svg" width="128" alt="Vigía"></p>

<h1 align="center">Vigía for Linux</h1>
<p align="center"><b>Write Markdown visually. See it like GitHub.</b></p>

<p align="center"><b>English</b> · <a href="README.es.md">Español</a> · <a href="README.ja.md">日本語</a></p>

<p align="center"><img src="docs/images/main_en.png" width="560" alt="The visual editor of Vigía"></p>

Gabriel Castiglia · version 3.6.7 · GPL-2.0-only

> **64-bit Linux (x86-64) with GTK 4.12 or later and WebKitGTK for GTK 4** (`libwebkitgtk-6.0`). Made for
> Debian 13, Ubuntu 24.04, Linux Mint 22 or newer, on X11 and on Wayland; tested on Linux Mint 22.3 with the
> Cinnamon desktop (X11), and on Wayland only on a virtual screen (Weston). Other desktops, such as GNOME and KDE
> Plasma, are not tested yet.

Vigía is a Markdown viewer and editor. Format with buttons — headings, bold, lists, tables, code — and Vigía writes
the Markdown tags for you; or edit the Markdown itself with a live preview beside it. Documents are shown exactly as
GitHub shows them, in a light or dark theme. *Vigía* is Spanish for a lookout, the one who keeps watch from the tower.
Windows version: <https://github.com/Gabriel-Castiglia/vigia-windows> · macOS version:
<https://github.com/Gabriel-Castiglia/vigia>. The editor page is the same in all of them, so a document looks and
behaves the same. Vigía for Linux is based on the Windows version 3.6.x; what that one has and this one does not yet
is listed under [Not in the Linux version yet](#not-in-the-linux-version-yet).

- **Three views:** the visual editor, the Markdown source with a live preview, and the GitHub view, read only
  (`Ctrl+1`, `Ctrl+2`, `Ctrl+3`). GitHub alerts, Mermaid diagrams, math, footnotes, emoji and tables that fit.
- **Live reload:** when another program changes the open file, Vigía shows the new text at once, keeps you where you
  were reading and marks what changed for a few seconds. It also follows programs that save by writing a new file and
  renaming it over the old one.
- **Keeps your formatting:** only what you edit changes on save, down to the part of a line you touched; the line
  endings (LF or CRLF), the line break at the end and a BOM stay as the file had them. Files must be in UTF-8: one in
  another encoding opens read only, and *Save as* makes a copy in UTF-8.
- **Tabs**, a **Files panel** with favourites, the **outline** of the headings and a **search** in the open folders.
- **Autosave**, crash recovery, spell check in several languages at once, export to one self-contained HTML page.
- English, Spanish and Japanese; light, dark or as-the-system theme and twelve colours.

## Download and install

- **Debian package:** `vigia_<version>_amd64.deb` from [Releases](https://github.com/Gabriel-Castiglia/vigia-linux/releases/latest).
  Open it with the software installer of your desktop, or:

  ```sh
  sudo apt install ./vigia_3.6.7_amd64.deb
  ```

  Vigía appears in the applications menu (Office) and as the command `vigia`, and is offered to open `.md` files. It
  starts in the language of the desktop when that is Spanish or Japanese, in English otherwise.
- **To uninstall:** `sudo apt remove vigia`. Your settings in `~/.config/vigia` are kept.

## The three views

<p align="center"><img src="docs/images/source_en.png" width="520" alt="The Markdown view, with the preview beside it"></p>

- **Visual** (`Ctrl+1`): the formatted document. The toolbar and the *Format* menu add headings, bold, italic,
  strikethrough, quotes, lists, task lists, tables, pictures, links and code; Vigía writes the tags.
- **Markdown** (`Ctrl+2`): the text with its tags on the left and a live preview on the right.
- **GitHub** (`Ctrl+3`): read only, the page exactly as GitHub will show it. `[[name]]` links open the Markdown file of
  that name in the open folders, as in a wiki (a missing one is red).

On a narrow window the buttons that do not fit go into a ⋯ menu at the end of the toolbar. The *Edit | Read
only* switch (`Ctrl+Shift+L`) locks the text so nothing changes by mistake. Properties at the top of a
file (front matter) are shown as a folded box and saved as written. Pictures may be relative, in other folders
(`../`), absolute paths, `![[picture.png|300]]` (Obsidian, looked for in the open folders) or `![alt|300](a.png)`.

<p align="center"><img src="docs/images/preview_dark_en.png" width="520" alt="The GitHub view in the dark theme"></p>

## Tabs

Several documents in one window, each with its own undo history and scroll position: `Ctrl+N` new tab, `Ctrl+W`
closes one, `Ctrl+Tab` or `Ctrl+PageDown` switch, `Ctrl+Shift+T` reopens the last one closed. Drag a tab to move it;
the middle button closes it; the right button has *Close the other tabs*, *to the right* and *all*. A click in the
Files panel opens a passing tab (its name in italics) that the next click reuses; typing in it, or a double click on
the tab, keeps it. With *File → Reopen tabs at start* the next start opens the same files again.

## The Files panel

Open a folder (*File → Open folder…*, `Ctrl+Shift+E` shows or hides the panel) and browse its Markdown files in a tree
beside the document, like VS Code or Obsidian; several folders at once. The panel follows what other programs do on
disk.

- **Favourites:** the star on a file or folder puts it in one list at the top of the panel; right-click it to move it,
  sort the list or remove the items that no longer exist. *View → Recent files in the panel* adds a RECENT block.
- **Order** (the arrows button): as opened, by name A → Z or Z → A, or recently modified first. *Pin to top* keeps a
  folder first, and *File → Folders at start* chooses what the panel shows when Vigía starts: the last session's
  folders, none, or only the pinned ones.
- **New Markdown file** and **New folder** (the first two buttons of the toolbar, or right-click a folder), **Rename**
  (`F2`) and **Delete** (`Del`) need the tree unlocked: the padlock at the top of the panel. The open folders
  themselves are closed from their menu, not renamed or deleted. A deleted item goes to the
  desktop's Trash; where there is none (some network folders and removable drives) the question says it is for good.
  Its tabs close without saving (also those of the files inside a deleted folder), and it leaves the favourites and
  the recent files.
- **Convert to TXT** writes a `.txt` next to the file, as the document reads in the GitHub view.
- **Open in a dedicated instance** (right-click a folder) opens the folder in a Vigía of its own, with its own window,
  settings and tabs; *Desktop shortcut (dedicated instance)* puts a launcher for it on the desktop. From a terminal:
  `vigia --profile "Name" folder`.

## Contents, search and find

- **Outline** (`Ctrl+Shift+O`, the CONTENTS pane): the headings of the document; a click goes to one.
- **Search in the folders** (`Ctrl+Shift+F`): every Markdown file of the open folders, results by file and line; a click
  opens the file at the match.
- **Find and replace** in the document (`Ctrl+F`, `Ctrl+H`, `F3` and `Shift+F3`), with *Match case*.
- **Layout** (*View → Layout*, or the last button of the toolbar): the Files and Contents panes on either side of the
  text, one above the other or side by side. *View → Text width* widens the column up to the whole window.

<p align="center"><img src="docs/images/layout_en.png" width="420" alt="The layouts of the panes"></p>

## Saving, live reload and recovery

- **Autosave**, on by default: a file with a name saves itself a moment after you stop typing (the *Autosave* button
  of the toolbar, or *File → Autosave*). It never writes over a change made by another program.
- **Live reload:** a change made on disk by another program shows at once. If you have unsaved changes, Vigía asks
  first: *Keep my changes* or *Reload*. When a save finds such a change, `Esc` in that question cancels the save: nothing
  is written over the file, and nothing is reloaded.
- **Recovery:** every 20 seconds, and when the session ends, a document with unsaved changes leaves a draft in
  `~/.local/state/vigia/recovery`. If Vigía closes without saving, the next start offers to recover each draft. If only
  the editor page stops (out of memory, for example), it starts again by itself from that draft, or from the file.
- **Export to HTML** writes one page with GitHub's look, the diagrams drawn and the document's pictures inside it, so it
  shows the same anywhere. **Print / PDF** prints the GitHub view (the print dialog can save a PDF).

## Spell check, themes and language

- **Spell check** (*Edit → Spell check*, on from the start, with English, Spanish and Japanese chosen) underlines
  words no chosen language knows; right-click one for suggestions,
  *Ignore* (until Vigía closes) or *Add to dictionary*. *Edit → Spell check languages and dictionary…* chooses the
  languages checked at once, from the Hunspell dictionaries of the system (`hunspell-en-us`, `hunspell-es`…), adds
  another Hunspell dictionary and lists the words you added. Japanese is never marked.
- **Theme** (*View → Theme…*): light, dark or automatic (follows the desktop), and twelve colours for the icon and the
  highlights; sky blue by default.
- **Language:** *View → Language*, English, Spanish or Japanese, at once.
- **Zoom:** the bar at the bottom right, `Ctrl` + mouse wheel, `Ctrl++`, `Ctrl+-` and `Ctrl+0`.

<p align="center"><img src="docs/images/theme_en.png" width="320" alt="The theme window"> <img src="docs/images/spell_en.png" width="320" alt="The spell check window"></p>

## Links

Links in a document open only web pages, e-mail, other Markdown files (in a tab), pictures and PDFs (in their viewer).
A link to any other file — a program, a script — shows it in the file manager instead of running it.

## Updates

*Help → Check for updates…*, and once a day by itself (it can be turned off in *Help → About Vigía*). When there is a
newer version, Vigía offers *Update now*, *What's new* or *Later*. The package is downloaded with its signature, made
with one of the release keys and good only for Vigía, the version offered and that very package; a package without a
valid one is deleted and never installed, and of a release that has no such signature only the page is offered. Every
document with changes is saved or asked about. Then `pkexec` asks for the administrator password and runs
`/usr/libexec/vigia/install-update`, which copies the package into a new folder only root can write, checks the
signature again on that copy and that it is the version offered, and installs the copy with `apt-get`: a package
changed in the meantime, or another version, is refused. The new Vigía opens with the same tabs.

<p align="center"><img src="docs/images/about_en.png" width="360" alt="The About window"></p>

## Menus and shortcuts

Every entry of the menu bar, with the shortcut the program shows; › opens a submenu.

### File

| Entry | Shortcut |
|---|---|
| New tab | `Ctrl+N` |
| Open… | `Ctrl+O` |
| Open recent › the sample, the last files opened, *Clear list* | |
| Open folder… | |
| Close all folders | |
| Folders at start › *Reopen the folders of the last session* · *Start clean, with no folders* · *Start clean, only with the pinned folders* | |
| Save | `Ctrl+S` |
| Save as… | `Ctrl+Shift+S` |
| Autosave | |
| Reopen tabs at start | |
| Preview tab for files from the panel (the passing tab; off, every click opens a tab of its own) | |
| Export to HTML… | |
| Print / PDF… | `Ctrl+P` |
| Show in folder (the file manager, with the file selected) | |
| Close tab | `Ctrl+W` |
| Reopen closed tab | `Ctrl+Shift+T` |
| Exit | `Ctrl+Q` |

### Edit

| Entry | Shortcut |
|---|---|
| Undo · Redo | |
| Find… | `Ctrl+F` |
| Replace… | `Ctrl+H` |
| Find next (previous: `Shift+F3`) | `F3` |
| Read only | `Ctrl+Shift+L` |
| Spell check | |
| Spell check languages and dictionary… | |

### Format

| Entry | Shortcut |
|---|---|
| Bold · Italic · Strikethrough · Inline code | |
| Heading › H1 … H6 · Paragraph | |
| Quote · Bulleted list · Numbered list · Task list · Code block · Horizontal rule · Indent · Outdent | |
| Insert table · Insert link · Insert image | |

### View

| Entry | Shortcut |
|---|---|
| Visual editor | `Ctrl+1` |
| Markdown source | `Ctrl+2` |
| GitHub preview | `Ctrl+3` |
| Files panel | `Ctrl+Shift+E` |
| Outline | `Ctrl+Shift+O` |
| Search in the folders | `Ctrl+Shift+F` |
| Recent files in the panel | |
| Layout › six layouts · *Choose a layout visually…* | |
| Text width › *Normal (as on GitHub)* · *Wide* · *Very wide* · *The whole window* | |
| Theme… | |
| Zoom in | `Ctrl++` (or `Ctrl+=`) |
| Zoom out | `Ctrl+-` |
| Reset zoom | `Ctrl+0` |
| Language › English · Español · 日本語 | |

### Help

| Entry | Shortcut |
|---|---|
| User manual (this guide, as a PDF) | `F1` |
| Markdown guide (GitHub), in the browser, in the language of the menus | |
| Sample document — a tour of the three views | |
| Show sample in Open recent | |
| Check for updates… | |
| About Vigía | |

### Other keys and right-click menus

- **Tabs:** `Ctrl+Tab` or `Ctrl+PageDown` next, `Ctrl+Shift+Tab` or `Ctrl+PageUp` previous. Right-click a tab:
  *Close tab*, *Close the other tabs*, *Close the tabs to the right*, *Close all tabs*, *Reopen closed tab*.
- **Files panel:** `F2` renames and `Del` deletes the selected item (with the tree unlocked). Right-click a file or
  folder: *Open*, *Copy path*, *Show in folder*, *Add to favourites*; *New Markdown file* and *New folder* (on a
  folder), *Rename*, *Delete*, *Convert to TXT* (on a file); *Open in a dedicated instance* and *Desktop shortcut
  (dedicated instance)* (on a folder); and on an open folder *Pin to top*, *Move up*, *Move down*, *Close this
  folder*. Right-click a favourite: *Remove from favourites*, *Move up*, *Move down*, *Sort A → Z*, *Remove the ones
  that no longer exist*, *Empty the list…*. Right-click a recent file: *Hide recent files*.
- **The panel's header:** the padlock, *Refresh*, the order (the arrows) and *Add folder…*.
- **The status bar:** the words of the document, and the zoom: −, the slider, + and the percentage (a click goes back
  to 100 %).
- **Deleting:** the question has *Don't ask again in this window*.

## Not in the Linux version yet

The Windows version 3.6.x has these, and this one does not yet:

- a colour of its own for each folder of the Files panel;
- one button that folds every folder, or opens them all;
- moving files and folders by dragging them in the tree, and undo and redo of renames and moves;
- dragging a pane by its title to an edge of the window (here: *View → Layout*), and reordering favourites by
  dragging (here: right-click → *Move up* / *Move down*);
- *File → New window* (a second window of the same instance);
- the position of the window, and a width of its own for each layout of the panes, kept for the next start;
- tool folders (`node_modules`, `bin`, `obj`…) left out of the tree and of the search, and *Match case* and one result
  for each match in the search (here: one for each line, 500 at most);
- *Open with Vigía* on a folder in the file manager;
- spelling dictionaries of its own, among them the Spanish of Uruguay (here: the Hunspell dictionaries of the
  system);
- the theme colour on the program's icon outside its own windows.

## Troubleshooting

| What happens | What to do |
|---|---|
| The formatting buttons are grey | They work in the Visual and Markdown views with *Edit* chosen (`Ctrl+1`, `Ctrl+Shift+L`). |
| *New Markdown file*, *New folder*, *Rename* or *Delete* do nothing | Unlock the tree: the padlock at the top of the Files panel. |
| No word is underlined | Install a dictionary (`sudo apt install hunspell-en-us hunspell-es`) and choose it in *Spell check languages and dictionary…*. |
| Vigía closed unexpectedly | Start it again: it offers to recover every unsaved document. |
| A picture does not show | A picture shows when its path is right; a `![[name]]` is looked for in the document's folder and the open folders. |
| The window stays blank on an old graphics driver | Start it with `WEBKIT_DISABLE_DMABUF_RENDERER=1 vigia`. |

Preferences are stored in `~/.config/vigia/settings.ini`, with the previous save in `settings.ini.bak`, read if the file
itself is damaged; deleting `settings.ini` while Vigía is closed resets them.

<!-- end of the user guide -->

## Technical notes

The editor is a web page (`web/`: TOAST UI Editor, marked, Mermaid, KaTeX, highlight.js, DOMPurify), the same page as in
the Windows version, shown by WebKitGTK; the program around it is C with GTK 4. The page is kept as safe as on
Windows: it comes from `vigia-app://app/` (only the program's own folder is served) with a Content Security Policy
that runs only the program's scripts, so a `<script>` written in a document never runs and the HTML of a document is
cleaned before it is shown; the document's pictures come from `vigia-doc://doc/<path>`, served only when the document
may reach the file (its folder, and the Files panel's folders it is inside) or when it is a picture; the page never
navigates, opens no windows, gets no permissions (camera, location, notifications), has no developer tools, WebAudio
or WebGL, and uses an ephemeral network session, so WebKit keeps nothing on disk. Spell check uses Enchant. Files are
written through a temporary file renamed over the old one, keeping the permissions; a file that is a link is written
where it points, and a read-only file is refused.

## Build

```sh
sudo apt install build-essential pkg-config libgtk-4-dev libwebkitgtk-6.0-dev libjson-glib-dev libsoup-3.0-dev \
                 libgnutls28-dev libenchant-2-dev python3 librsvg2-bin xvfb xdotool weston
make                # build/bin/vigia; it runs from there, with the web/ and samples/ of the tree
make check          # the self-test (on a virtual screen) and the source audit
make deb            # out/vigia_<version>_amd64.deb
sudo make install   # or this, into /usr/local (PREFIX=... to change it)
```

The version is written only in `src/version.h`; the program, the package, the man page and the guides read it from
there. `make shots` takes the screenshots on a virtual screen and `make guides` writes the user guides
(`python3-docx`, LibreOffice and `poppler-utils`). `xdotool` and `weston` are needed only by
`tools/check_window.sh`.

Tested with: Linux Mint 22.3 (kernel 6.8), GCC 13.3, GTK 4.14.5, WebKitGTK 2.52.6, Enchant 2.3.3, on the Cinnamon 6.6
desktop (X11), and on virtual screens: X11 (Xvfb) and Wayland (Weston 13, headless and nested). Other desktops, such as
GNOME and KDE Plasma, will be tested later.

### Release signatures

A release carries the package and two signatures of it, so every installed copy finds the one it checks. Both are the
base64 text of an ECDSA P-256 / SHA-256 signature (r and s, 64 bytes) by one of the two release keys, whose public
halves are in `src/signature.c`:

| File | What is signed | Checked by |
|---|---|---|
| `vigia_<version>_<arch>.deb.sigv2` | the line `vigia-linux <version> <sha256>` in UTF-8, with one space between its parts and no line break at the end: the release's tag without the `v`, and the package's SHA-256 in lower-case hexadecimal | the versions after 3.6.5 |
| `vigia_<version>_<arch>.deb.sig` | the bytes of the package | 3.6.5 and earlier |

Vigía makes that line itself, from the version it offered and the package it downloaded, and `install-update` makes it
again from its own copy.

## Checks

| Command | What it proves |
|---|---|
| `make check` | `vigia --selftest` on a virtual screen, then `tools/audit_sources.py`. |
| `vigia --selftest=<log>` | Throw-away files: every interface text in the three languages with the same placeholders; the page addresses and what a document may reach (links out of the folder included); reading and writing with BOM, CRLF, other encodings, links and permissions; deleting a folder with a link in it; `[[name]]` links; the pictures of an exported page; versions, releases and their signature (good only for this program, that version and those bytes); how an update is installed (from a copy only root can write, with stand-ins for `apt-get` and `dpkg-deb`: a package changed after the check, or a link in its place, is refused). Then the real editor page: a document with a script, an event handler and a picture is shown in the GitHub view (nothing of it runs, eval is refused, a file out of reach is not served), saved byte for byte, replaced on disk by another program and reloaded, exported to HTML and converted to text, and back after its page's process ends; a save over a file another program changed asks, and `Esc` there neither writes nor reloads. Last, a file and a folder are deleted in the Files panel: their tabs close (also one whose page had not opened yet), they leave the favourites and the recent files, and no save or autosave brings them back. Exit code = failures. |
| `tools/check_window.sh x11`, `tools/check_window.sh wayland` | The real window on a private screen (Xvfb; Weston for Wayland): a word typed with the keyboard is autosaved, and a file replaced by another program is not written over. |
| `tools/audit_sources.py` | License headers, comments in English, line endings, the version only in `src/version.h`, every interface text in the three languages, no dead code (calibrated first). |

---

## License

Free software under the **GNU General Public License, version 2 only** (GPL-2.0-only), with no warranty — see
[`LICENSE`](LICENSE). © 2026 Gabriel Castiglia. Icon: a spyglass drawn for Vigía (2026), under the GPL-2.0 like the
rest.

| Component | License |
|---|---|
| TOAST UI Editor, ProseMirror, marked (+ alert, footnote, KaTeX extensions), github-markdown-css, Mermaid, KaTeX, gemoji | MIT |
| highlight.js, jsdiff | BSD-3-Clause |
| DOMPurify | MPL-2.0 (under the MPL-2.0 option of its MPL-2.0 / Apache-2.0 dual license) |
| [GTK 4](https://gtk.org), [WebKitGTK](https://webkitgtk.org), [Enchant](https://abiword.github.io/enchant/), [libsoup](https://libsoup.org), [JSON-GLib](https://gitlab.gnome.org/GNOME/json-glib), [GnuTLS](https://gnutls.org) | LGPL |
| Spelling dictionaries, from your distribution | their own licenses |

Every license text of the editor page's packages is in [`web/THIRD-PARTY-LICENSES.txt`](web/THIRD-PARTY-LICENSES.txt)
(installed in `/usr/share/doc/vigia`, or in `/usr/local/share/doc/vigia` after `sudo make install`). Version
history: [`CHANGELOG.md`](CHANGELOG.md).
