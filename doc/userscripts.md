# Userscripts

Selain loads GreaseMonkey-style userscripts from:

```
~/.config/selain/scripts/
```

Each regular `*.js` / `*.user.js` file that contains a `==UserScript==` metadata
block is parsed at startup and injected through WebKit’s user-content manager.
Hidden files (names starting with `.`) are ignored.

Disable injection with `:set userscripts=false` (or in
`~/.config/selain/init.selain`). Reload from disk with `:userscripts-reload`
(`:usr`). List installed scripts with `:userscripts` (`:us`).

Scripts with **no usable `@match` or `@include`** are not installed. Legacy
`@include /regex/` forms are skipped with a warning.

## `@grant`

| `@grant` | Where the script runs | APIs |
|----------|------------------------|------|
| omitted | Page world | None. Same as a normal page script. |
| `none` | Page world | None. `none` wins if other grants are also listed. |
| one or more APIs | Isolated WebKit world | `GM.info`, `unsafeWindow`, and the granted APIs. |

Granted scripts also get legacy `GM_*` names for those APIs. `GM_*` functions
return Promises, same as `GM.*`. They are not the synchronous GreaseMonkey 3
functions.

`GM.info` is filled in from the metadata (`scriptHandler` is `"Selain"`).
`unsafeWindow` is the isolated world's global. The DOM (`document`, elements)
is the page DOM. WebKit does not expose the page's JavaScript objects here, so
`unsafeWindow.somePageGlobal` does not see variables the page set on its
`window`.

Sandboxed scripts are wrapped in an async strict-mode function, so `await`
works at the top level. `@require` libraries
run after `GM` is created and before the script body. `@run-at document-idle`
waits until the page `load` event; `document-start` and `document-end` inject
at those WebKit times. Page-world scripts are not wrapped, and `document-idle`
injects at document end.

## Values

`GM.getValue`, `GM.setValue`, `GM.deleteValue`, and `GM.listValues` store JSON
values per script:

```
~/.config/selain/scripts-data/<script-id>/values.json
```

The id is a hash of the script path, `@namespace`, and `@name`. It is
`GM.info.uuid`. `:userscripts-clear-data *` deletes every script's values.
`:userscripts-clear-data <name-or-id>` deletes one script. Cached
`@require` / `@resource` files in the same directory are left in place.

## Pages, clipboard, notifications, menu

| API | Behavior |
|-----|----------|
| `GM.openInTab(url)` | Opens a foreground tab. |
| `GM.openInTab(url, true)` | Opens a background tab. `true` means background. |
| `GM.openInTab(url, { active: false })` | Same as a background tab. |
| `GM.setClipboard(text)` | Copies text. |
| `GM.notification(text)` or `GM.notification({ text, title })` | Shows a status message. Image and click handlers are ignored. |
| `GM.registerMenuCommand(name, callback, accessKey)` | Adds a command. Run it with `:userscript-menu` (`:usm`). |

`accessKey` is shown in the menu and is not bound as a global key, so it does
not replace Selain's keyboard bindings. Commands are cleared on
`:userscripts-reload` and registered again when a matching page loads the
script. The callback runs in the current view.

Allowed tab URL schemes are `http`, `https`, `finger`, `gemini`, `gopher`, and
`gophers`.

## `GM.xmlHttpRequest` and `@connect`

`GM.xmlHttpRequest(details)` returns a Promise and also calls `onload`,
`onerror`, or `ontimeout` on `details`. Supported fields: `method`, `url`,
`headers`, `data`, `timeout` (milliseconds), `responseType` (`text`, `json`,
`arraybuffer`), `anonymous`. Sync requests, `abort`, and upload progress are
not supported.

A request is sent only when `@connect` allows its host. With no `@connect`,
every request fails.

| Pattern | Allows |
|---------|--------|
| `*` | Any `http` or `https` host. |
| `self` | The host of the page the script is running on. |
| `localhost` | `localhost`, `127.0.0.1`, and `::1`. |
| `example.com` | That host only. |
| `.example.com` or `*.example.com` | That host and its subdomains. |

Other schemes are rejected. Redirects must also match `@connect`.

Unless `anonymous: true`, the request sends cookies the browser has stored for
that URL and writes `Set-Cookie` back into the browser cookie jar.

## `@require` and `@resource`

On startup and `:userscripts-reload`, Selain downloads each `http`/`https`
`@require` and `@resource`. Failures are warnings (see `:userscripts` and the
terminal). A previously cached copy is used when the network fetch fails.
`GM.getResourceUrl(name)` resolves to a `data:` URL. `:userscripts-reload`
waits for those downloads.

## Example

```javascript
// ==UserScript==
// @name         Example
// @match        https://example.com/*
// @include      *://*.example.org/*
// @exclude      https://example.com/admin/*
// @run-at       document-end
// @noframes
// ==/UserScript==

document.documentElement.dataset.selainExample = "1";
```

A counter that survives reloads:

```javascript
// ==UserScript==
// @name         Visit counter
// @namespace    https://example.com/selain
// @match        https://example.com/*
// @grant        GM.getValue
// @grant        GM.setValue
// ==/UserScript==

const visits = (await GM.getValue("visits", 0)) + 1;
await GM.setValue("visits", visits);
document.title = "Visits " + visits;
```

More samples live in `examples/userscripts/`.

## Supported headers

| Header | Behavior |
|--------|----------|
| `@name` | Shown in `:userscripts`. Defaults to `unnamed`. |
| `@namespace` | Part of the script id. |
| `@description`, `@version`, `@author` | Copied into `GM.info`. |
| `@homepage`, `@homepageURL`, `@supportURL` | Copied into `GM.info`. |
| `@match` | Chrome-style match pattern → WebKit allow list. |
| `@include` | Glob with a scheme (`https://…`, `*://…`) → allow list. `*` and `<all_urls>` become `*://*/*`. |
| `@exclude` | Same as `@include`, but added to the WebKit block list. |
| `@run-at` | `document-start`, `document-end`, or `document-idle`. |
| `@noframes` | Inject only into the top frame. |
| `@grant` | See above. `GM.getValue` and `GM_getValue` are the same grant. |
| `@connect` | Hosts `GM.xmlHttpRequest` may call. |
| `@require` | Script URL fetched and run before the user script. |
| `@resource` | Named URL fetched for `GM.getResourceUrl`. |

## Not implemented

These GreaseMonkey / Tampermonkey APIs are not available: `GM.download`,
`GM.cookie`, `GM.addStyle`, `GM.addElement`, `GM.webRequest`, script install
from `@updateURL` / `@downloadURL`, and `@include` regular expressions.

## Notes

- Built-in helpers (scroll helper, theme CSS) are separate; `:userscripts-reload`
  only replaces scripts loaded from `~/.config/selain/scripts/`.
- After changing scripts, run `:userscripts-reload` or restart Selain. Already
  loaded pages need a reload for the new script to run.
- Warnings from metadata and downloads are printed to the terminal and listed
  by `:userscripts`.
