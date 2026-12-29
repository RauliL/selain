# Keyboard shortcuts

Following keyboard shortcuts work when the browser is in normal mode. Keyboard
shortcuts can be customized with `:bind` and `:unbind` commands.

## Switching between modes

|Key|                                                     |
|----|----------------------------------------------------|
|`:` |Enter command mode.                                 |
|`i` |Enter insert mode.                                  |
|`gi`|Focus first input or textarea and enter insert mode.|

## Tab management

|Key|                                                  |
|---|--------------------------------------------------|
|`r`              |Reload current tab.                 |
|`R`              |Reload current tab, bypassing cache.|
|`t`              |Open new tab.                       |
|`T`              |Open searchable view list.          |
|`x`              |Close current tab.                  |
|`X`              |Reopen most recently closed tab layout (multi-level undo).|
|`J`, `gT`        |Switch to previous tab.             |
|`K`, `gt`        |Switch to next tab.                 |
|`Alt-1` … `Alt-9`|Switch to tab 1–9.                  |
|`Alt-0`          |Switch to tab 10.                   |
|`g0`             |Switch to first tab.                |
|`g$`             |Switch to last tab.                 |

## Split management

These bindings follow Vim's `Ctrl-W` window commands.

|Key|                                           |
|---|-------------------------------------------|
|`Ctrl-W s`|Split the current view horizontally.|
|`Ctrl-W v`|Split the current view vertically.  |
|`Ctrl-W h`|Focus the split to the left.        |
|`Ctrl-W j`|Focus the split below.              |
|`Ctrl-W k`|Focus the split above.              |
|`Ctrl-W l`|Focus the split to the right.       |
|`Ctrl-W w`|Cycle to the next split.            |
|`Ctrl-W W`|Cycle to the previous split.        |
|`Ctrl-W q`|Close the current split.            |
|`Ctrl-W c`|Close the current split.            |
|`Ctrl-W o`|Close all other splits.             |

## Navigating the page

|Key             |                                     |
|----------------|-------------------------------------|
|`f`             |Open link in current tab.            |
|`F`             |Open link in new tab.                |
|`k`             |Scroll up.                           |
|`j`             |Scroll down.                         |
|`h`             |Scroll left.                         |
|`l`             |Scroll right.                        |
|`d`, `Page Down`|Scroll a half page down.             |
|`u`, `Page Up`  |Scroll a half page up.               |
|`gg`, `Home`    |Scroll to top of the page.           |
|`G`, `End`      |Scroll to bottom of the page.        |
|`p`             |Open URI from clipboard.             |
|`P`             |Open URI from clipboard in a new tab.|
|`yy`            |Copy current URI to clipboard.       |
|`+`             |Zoom in by 10%.                      |
|`-`             |Zoom out by 10%.                     |
|`Ctrl+0`        |Reset zoom.                          |

## Navigating history

|Key|                                        |
|---|----------------------------------------|
|`H` |Go back in session history.            |
|`L` |Go forward in session history.         |
|`zd`|Open the download list.                 |
|`zh`|Open searchable persistent visit history.|

## Navigating the URL hierarchy

|Key |                                       |
|----|---------------------------------------|
|`gu`|Go up one level in the URL hierarchy.  |
|`gU`|Go up to the root of the URL hierarchy.|
|`ge`|Edit current URI with `:open`.         |
|`gE`|Edit current URI with `:open-tab`.     |

## Searching

|Key|                                          |
|---|------------------------------------------|
|`/`|Enter find mode.                          |
|`?`|Enter backwards find mode.                |
|`n`|Cycle forward to the next find match.     |
|`N`|Cycle backward to the previous find match.|
