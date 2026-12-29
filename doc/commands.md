# Commands

Selain currently supports following commands:

|Command       |Shortcut|                                       |
|--------------|--------|---------------------------------------|
|`:back`       |`:b`    |Goes back in browsing history.         |
|`:bind`       |        |Add keyboard binding.                  |
|`:bookmark`   |`:bm`   |Opens or adds bookmarks.               |
|`:command`    |`:c`    |Switches to command mode.              |
|`:downloads`  |`:dl`   |Opens the download list.               |
|`:downloads-clear`|`:dlc`|Clears finished download history.    |
|`:echo`       |`:ec`   |Displays given arguments as a notification.|
|`:execute`    |`:ex`   |Evaluates JS; runs result as a command.|
|`:forward`    |`:f`    |Goes forward in browsing history.      |
|`:go-root`    |`:gr`   |Goes up to the root of the URL hierarchy.|
|`:go-up`      |`:gu`   |Goes up one level in the URL hierarchy.|
|`:hint`       |`:h`    |Switches to hint mode.                 |
|`:hint-tab`   |`:ht`   |Switches to open new tab hint mode.    |
|`:history`    |`:hist` |Opens searchable visit history.        |
|`:history-clear`|`:histc`|Clears persistent visit history.     |
|`:insert`     |`:i`    |Switches to insert mode.               |
|`:insert-input`|`:ii`  |Focuses first input/textarea; insert mode.|
|`:insert-search`|`:is`  |Focuses first search input; insert mode.|
|`:inspector`  |`:insp` |Toggles developer tools.               |
|`:js`         |`:j`    |Runs JavaScript in the current tab.    |
|`:login`      |`:l`    |Fills login form.                      |
|`:only`       |`:on`   |Closes all splits except the current.  |
|`:open`       |`:o`    |Opens URI, domain, or search query.    |
|`:open-tab`   |`:ot`   |Same as `:open`, in a new tab.         |
|`:open-closed-tab`|`:oct`|Reopens the most recently closed tab layout.|
|`:paste`      |`:p`    |Opens clipboard text as URI/search.    |
|`:paste-tab`  |`:pt`   |Same as `:paste`, in a new tab.        |
|`:quit`       |`:q`    |Closes current split, or tab if alone. |
|`:qall`       |`:qa`   |Closes all tabs.                       |
|`:reload`     |`:r`    |Reloads page.                          |
|`:reload!`    |`:r!`   |Reloads page bypassing the cache.      |
|`:scroll`     |`:sc`   |Scrolls the current tab.               |
|`:search-next`|`:sen`  |Goes to next search result.            |
|`:search-prev`|`:sep`  |Goes to previous search result.        |
|`:session-clear`|`:sessc`|Deletes the saved session file.      |
|`:session-restore`|`:sessr`|Replaces open tabs with the saved session.|
|`:session-save`|`:sess`|Writes the current session to disk now.|
|`:set`        |`:se`   |Views/changes an setting.              |
|`:split`      |`:sp`   |Splits the current view horizontally.  |
|`:split-focus`|`:spf`  |Changes focus of splitted view.        |
|`:stop`       |`:s`    |Stops page from loading content.       |
|`:tab`        |`:t`    |Switches to tab given as 1-based index.|
|`:unbind`     |        |Remove keyboard binding.               |
|`:userscript-menu`|`:usm`|Runs a userscript menu command.     |
|`:userscripts` |`:us`   |Lists installed userscripts.           |
|`:userscripts-clear-data`|`:uscd`|Deletes stored userscript values.|
|`:userscripts-reload`|`:usr`|Reloads userscripts from disk.      |
|`:version`    |`:ve`   |Displays version number of the browser.|
|`:view-list`  |`:vl`   |Opens a searchable list of all views.  |
|`:vsplit`     |`:vs`   |Splits the current view vertically.    |
|`:yank`       |`:y`    |Copies current URI to clipboard.       |
|`:zoom`       |`:z`    |Changes zoom level of the current view.|

`:execute` evaluates a JavaScript expression in the current tab and runs the
resulting string as a browser command. Example:
`:execute "command :open " + window.location.href`.

`:js` takes a JavaScript expression or statement as argument and shows the
result (or an error) as a notification. Example: `:js document.title`.

`:bookmark` opens bookmarks from the [Buku](https://github.com/jarun/buku) manager
in a fuzzy picker. With no arguments it lists all bookmarks; otherwise it
searches by keyword. Use `:bookmark -t` / `:bookmark --tab` to open the
selection in a new tab, or `:bookmark -a [tags…]` to bookmark the current page
(optional comma-separated tags). Default binding: `zb`.

`:history` opens persistent visit history in a fuzzy picker (newest first).
With no arguments it lists recent visits; otherwise it searches URI and title.
Use `:history -t` / `:history --tab` to open the selection in a new tab.
History is stored in `~/.local/share/selain/history.sqlite`. Disable recording
with `:set history=false`. Default binding: `zh`.

`:history-clear` deletes all stored visits.

`:downloads` opens the download list (default binding: `zd`). In-progress
downloads can be cancelled; finished files can be opened. When a download
starts, Selain asks for a destination path (default: the Downloads directory)
and lets you cancel. `:downloads-clear` removes finished, failed, and cancelled
entries from history without deleting files. History is stored in
`~/.local/share/selain/downloads.json`.

`:session-save` writes open tabs (URIs, splits, split ratios, zoom, and focus)
to `~/.local/share/selain/session.json` immediately. The same file is updated
automatically while browsing and on quit when `session-save` is enabled.
`:session-clear` deletes that file only (not the closed-tab undo stack).
`:session-restore` replaces every open tab with the saved session. On the next
startup with no CLI URLs, tabs are restored when `session-restore` is enabled
(both settings default to `true`).

Closed tabs for `X` / `:open-closed-tab` are kept as a multi-level stack in
`~/.local/share/selain/closed-tabs.json` (up to 25 entries) when `session-save`
is enabled.

`:userscripts` lists scripts from `~/.config/selain/scripts/`. Selecting one
shows its id and the first load warning, if any. `:userscript-menu` runs
commands registered with `GM.registerMenuCommand` in the current view.
`:userscripts-clear-data *` deletes every script's stored values;
`:userscripts-clear-data <name-or-id>` deletes one. `:userscripts-reload`
re-reads scripts from disk and reinstalls them. See [userscripts.md](userscripts.md).

`:login` looks up the current page host in the [pass](https://www.passwordstore.org/)
store, decrypts a matching entry, and fills the login form. With one match it
fills immediately; with several it opens a fuzzy picker (filter seeded with the
host). Use `:login -u` / `:login -p` to fill only the username or password.
Default binding: `zl`.

`:split` and `:vsplit` accept an optional URI argument. Without one, the new
split loads the same URI as the current view.

`:zoom` sets the page zoom of the current view. Without an argument it shows
the current level. Absolute values use a percentage (`:zoom 120%`); relative
adjustments use a signed number of percentage points (`:zoom +20`,
`:zoom -5`).
