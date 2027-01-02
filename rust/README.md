# Rust prototype

This branch contains an isolated Rust GTK 4/WebKit 6 prototype. It is not a
replacement for the C++ application yet.

The prototype keeps the browser's keyboard-first interaction model: normal
mode captures Vim-style navigation keys before WebKit, `i` enters insert mode,
Escape returns to normal mode, and `:` or `o` opens the command entry. The
supported commands and features are intentionally limited.

Build and run it from the repository root with:

```shell
cargo run --manifest-path rust/Cargo.toml
```

The system GTK 4 and WebKitGTK 6 development libraries must be installed, as
they are for the existing C++ build.
