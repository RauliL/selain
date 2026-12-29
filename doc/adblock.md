# Ad blocking

Selain blocks ads and trackers with [Brave's adblock-rust](https://github.com/brave/adblock-rust)
engine. EasyList, Adblock Plus, and hosts lists are matched at request time.
Safari / WebKit content-blocker JSON is still applied with WebKit’s content
filter API.

Toggle with `:set adblock=true` / `:set adblock=false` (default is on). Put
`set adblock=false` in `~/.config/selain/init.selain` to disable at startup.

## Blocklist directory

Place one or more blocklist files in:

```
~/.config/selain/blocklists/
```

Every regular file in that directory (except hidden files starting with `.`) is
loaded when the browser starts. Supported formats:

| Format | Example | Notes |
|--------|---------|-------|
| EasyList / Adblock Plus text | `easylist.txt` | Loaded into the adblock-rust engine. Network rules and cosmetic hiding are applied. |
| Hosts | `hosts.txt` | Lines such as `0.0.0.0 ads.example`. |
| Safari / WebKit content-blocker JSON | `easylist.json` | Used as-is with WebKit content filters. |

A minimal starter list:

```shell
mkdir -p ~/.config/selain/blocklists
curl -fsSL -o ~/.config/selain/blocklists/easylist.txt \
  https://easylist.to/easylist/easylist.txt
```

The compiled engine is cached under `~/.cache/selain/adblock/`. JSON filters
are cached under `~/.cache/selain/content-filters/`. Source fingerprints live
next to those caches so unchanged lists are not rebuilt on every start.

Network requests are cancelled in the WebKit web process before they are sent.
Cosmetic rules hide matching elements after the page starts loading.

Scriptlet injection (`##+js`), `$redirect`, `$csp`, and `$removeparam` are not
applied yet.

## Automatic updates (planned)

The loader is built so a future updater can periodically download EasyList into
`~/.config/selain/blocklists/` (or call `selain::webkit::Context::load_blocklist`) without
changing how filters are applied. Until that exists, refresh lists by replacing
files in the blocklists directory and restarting selain.
