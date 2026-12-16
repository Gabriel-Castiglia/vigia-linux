# Changelog

English · [Español](CHANGELOG.es.md) · [日本語](CHANGELOG.ja.md)

## 3.6.7 — 2026-12-16

- **`Ctrl+S` asks while another program's change is being read.** Saving in the quarter of a second after the file
  changed on disk wrote over it without asking; it now asks the same question as at any other time, and its answer
  stands for that change.
- **A network folder that stops answering no longer freezes the window.** Whether the favourites, the recent files and
  the open folders are there is asked in the background, every few seconds, and the pane follows the answers; the rows
  under an open folder come from its listing.
- **"license" everywhere in English**, as in American English: *View license* in the menu, the manual page and the
  package.
- Updates always offer the amd64 package, the only one published.

## 3.6.6 — 2026-12-16

- **An update's signature is good for one program and one version only.** It now covers Vigía's name, the version offered
  and the package's SHA-256 (`vigia_<version>_<arch>.deb.sigv2`), so the package of another program or of another version,
  signed as well, does not pass for it. Vigía checks it on the downloaded package and `install-update` on its own copy.
  Without that signature nothing is installed, and only the page of the release is offered. Releases still carry the
  earlier `.sig`, which the installed copies up to 3.6.5 check.
- **`Esc` cancels a save over a file that another program changed.** In the question of `Ctrl+S`, `Esc` (and closing the
  question) neither writes over the file nor reloads it, and the next save asks again; it did the same as
  *Keep my changes*.
- **`Esc` no longer loses changes.** In *Save the changes?* when a tab closes, `Esc` cancels instead of closing without
  saving, and in the offer to recover a draft it keeps the draft for the next start.

## 3.6.5 — 2026-12-16

- **Your text is safe in more cases.** When the editor page's process stops (out of memory, for example), the page
  starts again with the last draft or with the file; it came back empty, and the next save wrote that over the file. A
  file opened in the Markdown view and edited in the Visual one changes only where you edit it, and switching views
  neither marks it as modified nor can be undone into an empty document. When the session ends, what was typed goes to
  the drafts.
- **Deleting for good no longer follows links to folders**: it emptied the folder a link pointed to.
- **A file that is not in UTF-8** opens read only, with a notice, and is never written over; *Save as* makes a copy in
  UTF-8. A read-only file is not written over either.
- **Reopen tabs at start** could close Vigía at start, and several files opened at once (`vigia a.md b.md`) could leave
  only the last one open: every file has its tab.
- Saving by hand asks first when another program changed the file and no notice of it arrived, and Autosave says so when
  it cannot save. Closing a tab that cannot be saved asks what to do; the window did not close and said nothing.
- Recovering the draft of a file that is already open uses its tab. *Save as* over a file open in another tab is refused.
- Saving keeps a file without a line break at the end as it is, and the line ends of a file that mixes them.
- **Files panel**: renaming, pinning or sorting keeps the folders unfolded; *New Markdown file* and *New folder* of the
  right-click menu work in that folder; the open folders are not renamed or deleted from the tree; a recent file has a
  menu of its own (it opened the one of the favourites); *Empty the list…* asks first; `F2` says when the tree is locked.
- A damaged `settings.ini` no longer loses the settings: the previous save is read. The width of the left pane is kept.
- Dedicated instances: folders with names in other alphabets, or with the same name, have one each, and the launcher
  works with any path.
- *Close the other tabs* and *Close all tabs* ask about one tab at a time, and *Cancel* stops there.
- Updates: dismissing the password window says so, and the tabs closed for the update open again.
- `Esc` closes every dialog; the zoom buttons have names for screen readers; every menu has its own access key for each
  entry; *Open recent* shows underscores and the new name of a renamed file; the theme follows the desktop without the
  settings portal too; the typographic apostrophe (*don’t*) is right in the spell check.
- The outline lists the headings of the view shown, so a click always lands on the right one.
- The sample document is the tour of the three views. `--shot` ends with 1 when the page did not load or came out blank.

## 3.6.4 — 2026-12-14

- **A new icon: a spyglass**, drawn flat like the lighthouse before it, cream with a black outline on the
  theme colour; the lens takes a lighter shade of that colour. The lighthouse is now the icon of Faro, another
  program by the same author.

## 3.6.3 — 2026-12-13

- **Deleting a file or a folder in the Files panel closes its tabs without saving**: the file's, those of the files
  inside the folder and a tab whose page had not opened yet. It also leaves *Favourites* and *Open recent*. A tab left
  open brought the deleted file back with `Ctrl+S` or with autosave. The Windows version already did this.
- **An update is installed from a copy only root can write.** The downloaded package stayed in the user's folder
  between the check of its signature and `pkexec apt-get install`, so another program of the same user could change
  it while the administrator password was asked for. Now pkexec runs `/usr/libexec/vigia/install-update`, which
  copies the package into a new folder of root's under `/var/cache`, checks the release signature on that copy (and
  that it is Vigía's package of the version offered) and has apt-get install the copy; a package changed meanwhile,
  or another signed release such as an older one, is refused and nothing is installed.
- Closing a tab while its page was still sending a message could make Vigía close unexpectedly.

## 3.6.2 — 2026-11-30

- **Documentation reviewed.** The README and the guides gain *Menus and shortcuts* and *Not in the Linux version yet*.
- *Help → User manual* finds the guide also after `sudo make install` (in `/usr/local/share/doc/vigia`).
- *Spell check languages and dictionary…* lists the chosen languages first and the others in alphabetical order;
  they came in no order.
- The About window says *View licence* (British spelling, as everywhere else).

## 3.6.1 — 2026-11-30

- **An exported HTML page with formulas no longer needs the network:** KaTeX's stylesheet goes into the page with
  its fonts, as the pictures already did. It was loaded from a CDN, so the formulas showed unstyled offline.

## 3.6.0 — 2026-11-30

The first version for Linux, based on the Windows version 3.6.0. Not in it yet: a colour for each folder, the
button that folds every folder, moving files by dragging them in the tree with undo, dragging panes and
favourites, *File → New window* in a dedicated instance, *Open with Vigía* on folders, dictionaries of its own and
the theme colour on the icon outside the program's windows.

- **The same editor page as on Windows** (TOAST UI Editor, marked, Mermaid, KaTeX), shown by WebKitGTK, in a GTK 4
  window written in C; on Wayland and X11. On a narrow window the toolbar buttons that do not fit go into a ⋯
  menu, as on Windows.
- Visual, Markdown and GitHub views, tabs, the Files panel with favourites, recent files, pinned folders, order and
  startup choice, Contents, search in the folders, find and replace, layouts of the panes, text width, zoom.
- Live reload with GFileMonitor (also for programs that save by renaming a new file over the old one), autosave that
  never writes over another program's change, recovery drafts, formatting, line endings and BOM kept on save.
- Spell check with Enchant and the system's Hunspell dictionaries, several languages at once.
- Export to self-contained HTML, print, Convert to TXT, `[[name]]` links and `![[picture]]` embeds.
- The page as safe as on Windows: only the program's scripts run, no navigation, no permissions, nothing kept on disk
  by WebKit, and a document reaches only its folder and the panel's folders it is inside.
- Delete goes to the desktop's Trash; dedicated instances (`--profile`) with a launcher on the desktop.
- Updates that install themselves: a Debian package signed with the release keys, installed with `pkexec apt-get`.
- English, Spanish and Japanese; light, dark or automatic theme and twelve colours.
- Debian package, man page, user guides (Word and PDF) in three languages, and `make check` with a self-test of the
  real editor page.
