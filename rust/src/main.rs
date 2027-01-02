use std::cell::Cell;
use std::rc::Rc;

use webkit6::gdk;
use webkit6::gtk;
use webkit6::prelude::*;
use webkit6::{LoadEvent, WebView};

#[derive(Clone, Copy, PartialEq, Eq)]
enum Mode {
    Normal,
    Insert,
    Command,
}

impl Mode {
    fn label(self) -> &'static str {
        match self {
            Self::Normal => "NORMAL",
            Self::Insert => "INSERT",
            Self::Command => "COMMAND",
        }
    }
}

fn main() -> gtk::glib::ExitCode {
    let application = gtk::Application::builder()
        .application_id("dev.rauli.selain.RustPrototype")
        .build();

    application.connect_activate(build_window);
    application.run()
}

fn build_window(application: &gtk::Application) {
    let web_view = WebView::new();
    web_view.set_hexpand(true);
    web_view.set_vexpand(true);

    let mode = Rc::new(Cell::new(Mode::Normal));
    let pending_g = Rc::new(Cell::new(false));
    let mode_label = gtk::Label::builder()
        .label(Mode::Normal.label())
        .width_chars(8)
        .build();
    mode_label.add_css_class("mode-label");
    let uri_label = gtk::Label::builder()
        .label("about:blank")
        .hexpand(true)
        .xalign(0.0)
        .ellipsize(gtk::pango::EllipsizeMode::End)
        .build();

    let status_bar = gtk::Box::new(gtk::Orientation::Horizontal, 8);
    status_bar.add_css_class("selain-status-bar");
    status_bar.append(&mode_label);
    status_bar.append(&uri_label);

    let command_entry = gtk::Entry::new();
    command_entry.set_placeholder_text(Some(":open URL or type URL"));
    command_entry.set_visible(false);
    command_entry.add_css_class("selain-command-entry");

    let layout = gtk::Box::new(gtk::Orientation::Vertical, 0);
    layout.append(&web_view);
    layout.append(&status_bar);
    layout.append(&command_entry);

    let window = gtk::ApplicationWindow::builder()
        .application(application)
        .title("Selain — Rust prototype")
        .default_width(960)
        .default_height(640)
        .child(&layout)
        .build();

    let uri_for_status = uri_label.clone();
    web_view.connect_load_changed(move |web_view, event| {
        if event == LoadEvent::Committed {
            uri_for_status.set_text(web_view.uri().as_deref().unwrap_or(""));
        }
    });

    let view_for_entry = web_view.clone();
    let mode_for_entry = mode.clone();
    let mode_label_for_entry = mode_label.clone();
    let uri_for_entry = uri_label.clone();
    let entry_for_focus = command_entry.clone();
    command_entry.connect_activate(move |entry| {
        let input = entry.text().to_string();
        entry.set_text("");
        entry.set_visible(false);
        mode_for_entry.set(Mode::Normal);
        mode_label_for_entry.set_text(Mode::Normal.label());
        view_for_entry.grab_focus();

        match parse_command(&input) {
            Ok(Some(uri)) => {
                uri_for_entry.set_text(&uri);
                view_for_entry.load_uri(&uri);
            }
            Ok(None) => {}
            Err(message) => {
                entry_for_focus.set_placeholder_text(Some(message));
                entry_for_focus.set_visible(true);
                mode_for_entry.set(Mode::Command);
                mode_label_for_entry.set_text(Mode::Command.label());
                entry_for_focus.grab_focus();
            }
        }
    });

    let key_controller = gtk::EventControllerKey::new();
    key_controller.set_propagation_phase(gtk::PropagationPhase::Capture);

    let view_for_keys = web_view.clone();
    let entry_for_keys = command_entry.clone();
    let mode_for_keys = mode.clone();
    let pending_g_for_keys = pending_g.clone();
    let mode_label_for_keys = mode_label.clone();
    key_controller.connect_key_pressed(move |_, key, _, _| {
        let mode_now = mode_for_keys.get();
        if mode_now == Mode::Insert {
            if key == gdk::Key::Escape {
                mode_for_keys.set(Mode::Normal);
                mode_label_for_keys.set_text(Mode::Normal.label());
                view_for_keys.grab_focus();
                return gtk::glib::Propagation::Stop;
            }
            return gtk::glib::Propagation::Proceed;
        }

        if mode_now == Mode::Command {
            if key == gdk::Key::Escape {
                mode_for_keys.set(Mode::Normal);
                mode_label_for_keys.set_text(Mode::Normal.label());
                entry_for_keys.set_visible(false);
                view_for_keys.grab_focus();
                return gtk::glib::Propagation::Stop;
            }
            return gtk::glib::Propagation::Proceed;
        }

        let key_text = key.to_unicode();
        if pending_g_for_keys.replace(false) && key_text == Some('g') {
            scroll_page(&view_for_keys, "window.scrollTo(0, 0)");
            return gtk::glib::Propagation::Stop;
        }

        match key_text {
            Some(':') | Some('o') => {
                mode_for_keys.set(Mode::Command);
                mode_label_for_keys.set_text(Mode::Command.label());
                entry_for_keys.set_placeholder_text(Some(if key_text == Some(':') {
                    ":open URL"
                } else {
                    "Open URL"
                }));
                entry_for_keys.set_visible(true);
                entry_for_keys.grab_focus();
                gtk::glib::Propagation::Stop
            }
            Some('i') => {
                mode_for_keys.set(Mode::Insert);
                mode_label_for_keys.set_text(Mode::Insert.label());
                gtk::glib::Propagation::Stop
            }
            Some('g') => {
                pending_g_for_keys.set(true);
                gtk::glib::Propagation::Stop
            }
            Some('j') => {
                scroll_page(&view_for_keys, "window.scrollBy(0, 60)");
                gtk::glib::Propagation::Stop
            }
            Some('k') => {
                scroll_page(&view_for_keys, "window.scrollBy(0, -60)");
                gtk::glib::Propagation::Stop
            }
            Some('h') => {
                scroll_page(&view_for_keys, "window.scrollBy(-60, 0)");
                gtk::glib::Propagation::Stop
            }
            Some('l') => {
                scroll_page(&view_for_keys, "window.scrollBy(60, 0)");
                gtk::glib::Propagation::Stop
            }
            Some('d') => {
                scroll_page(&view_for_keys, "window.scrollBy(0, window.innerHeight / 2)");
                gtk::glib::Propagation::Stop
            }
            Some('u') => {
                scroll_page(
                    &view_for_keys,
                    "window.scrollBy(0, -window.innerHeight / 2)",
                );
                gtk::glib::Propagation::Stop
            }
            Some('G') => {
                scroll_page(
                    &view_for_keys,
                    "window.scrollTo(0, document.body.scrollHeight)",
                );
                gtk::glib::Propagation::Stop
            }
            _ => gtk::glib::Propagation::Proceed,
        }
    });

    window.add_controller(key_controller);
    window.present();
    web_view.load_uri("about:blank");
}

fn parse_command(input: &str) -> Result<Option<String>, &'static str> {
    let input = input.trim();
    let target = match input.strip_prefix(":open") {
        Some(rest) if rest.is_empty() || rest.starts_with(' ') => rest.trim(),
        _ => input,
    };
    if target.is_empty() {
        return Ok(None);
    }

    let uri = if target.contains("://") || target.starts_with("about:") {
        target.to_owned()
    } else {
        format!("https://{target}")
    };

    if uri.chars().any(char::is_control) {
        return Err("Invalid URL");
    }
    Ok(Some(uri))
}

fn scroll_page(view: &WebView, script: &str) {
    view.evaluate_javascript(script, None, None, None::<&gtk::gio::Cancellable>, |_| {});
}

#[cfg(test)]
mod tests {
    use super::parse_command;

    #[test]
    fn accepts_urls_and_open_commands() {
        assert_eq!(
            parse_command("example.com").unwrap().as_deref(),
            Some("https://example.com")
        );
        assert_eq!(
            parse_command(":open https://example.com/path")
                .unwrap()
                .as_deref(),
            Some("https://example.com/path")
        );
        assert_eq!(
            parse_command("about:blank").unwrap().as_deref(),
            Some("about:blank")
        );
    }

    #[test]
    fn empty_command_does_not_navigate() {
        assert_eq!(parse_command("  ").unwrap(), None);
        assert_eq!(parse_command(":open ").unwrap(), None);
    }

    #[test]
    fn rejects_control_characters_in_urls() {
        assert!(parse_command("example.com\nbad").is_err());
    }
}
