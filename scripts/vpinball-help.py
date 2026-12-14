#!/usr/bin/env python3
# license:GPLv3+
"""Help window of vpinball-play.

Shows the quick help text with three buttons at the bottom: Continuer (play),
Éditeur (open the table editor) and Quitter. The aim is to reach the editor
without leaving the play entry point.

The text is laid out as a playfield: sections become cards, numbered items get
insert badges, key bindings become key caps, on an indigo / amber / teal
palette taken from the tables.

Exit codes, used by scripts/vpinball-play.sh:
  0  continue to the table list
  1  quit
  10 open the editor (vpinball -LiveEdit)
  3  GTK unavailable (the caller falls back to zenity / yad / kdialog)
"""

import argparse
import os
import re
import string
import sys
import time

RESPONSE_EDITOR = 10

LOGO = os.path.join("assets", "img", "logo", "vpinball-linux-logo.png")

KEY_LINE = re.compile(r"^\s{2,}(\S.*?)\s*\.{2,}\s*(\S.*)$")
NUMBERED = re.compile(r"^\s*(\d{1,2})\.\s+(.*)$")
RULES = re.compile(r"^\s*([-=])\1{2,}\s*$")

PALETTES = {
    # cabinet in the dark: indigo playfield, amber inserts, chrome key caps
    "dark": {
        "bg": "#131120",
        "header_a": "#1b1830",
        "header_b": "#26203f",
        "header_c": "#3a2030",
        "amber": "#f0a91f",
        "red": "#e2523f",
        "teal": "#35c4c9",
        "violet": "#8a63d2",
        "dot_off": "#322c4d",
        "card_bg": "#1b1829",
        "card_border": "#2b2745",
        "section": "#ffd166",
        "text": "#ddd8ee",
        "dim": "#b9b3d4",
        "key_bg": "#262139",
        "key_fg": "#9fe8ee",
        "key_border": "#3b3559",
        "key_shadow": "#4d4573",
        "btn_bg": "#221d34",
        "btn_fg": "#cfc9e6",
        "btn_border": "#3b3559",
        "btn_hover": "#2c2545",
        "btn_hover_fg": "#ffffff",
        "btn_hover_border": "#6b5fa0",
        "quit_fg": "#e29a92",
        "quit_border": "#5a3340",
        "quit_hover_fg": "#ffd9d3",
        "quit_hover_bg": "#3a2330",
    },
    # same table under a light desktop theme: cream playfield, printed cards
    "light": {
        "bg": "#f4eee1",
        "header_a": "#241f36",
        "header_b": "#33254a",
        "header_c": "#4a2733",
        "amber": "#e09a12",
        "red": "#c9482f",
        "teal": "#27959b",
        "violet": "#7a5bc0",
        "dot_off": "#d8cdb6",
        "card_bg": "#fffdf7",
        "card_border": "#e4d9c1",
        "section": "#a86f12",
        "text": "#2f2a44",
        "dim": "#6f6885",
        "key_bg": "#f6efdd",
        "key_fg": "#146d72",
        "key_border": "#ddd0b2",
        "key_shadow": "#c9bb98",
        "btn_bg": "#ece2cd",
        "btn_fg": "#3a3350",
        "btn_border": "#d5c8ab",
        "btn_hover": "#f7f0e1",
        "btn_hover_fg": "#1f1a30",
        "btn_hover_border": "#b8a882",
        "quit_fg": "#a4472f",
        "quit_border": "#e3c9bd",
        "quit_hover_fg": "#7d2d19",
        "quit_hover_bg": "#f7e6dd",
    },
}

CSS_TEMPLATE = string.Template(
    """
window.vpx-window,
.vpx-body { background-color: ${bg}; }
.vpx-header {
   background-image: linear-gradient(105deg, ${header_a} 0%, ${header_b} 48%, ${header_c} 100%);
   border-bottom: 2px solid ${amber};
   padding: 14px 20px 12px 20px;
}
.vpx-title { color: #ffffff; font-size: 25px; font-weight: 800; letter-spacing: 1px; }
.vpx-sub { color: ${amber}; font-size: 11px; font-weight: 700; letter-spacing: 5px; }
.vpx-dot { min-width: 9px; min-height: 9px; border-radius: 50%; }
.vpx-dot-amber { background-color: ${amber}; }
.vpx-dot-red { background-color: ${red}; }
.vpx-dot-teal { background-color: ${teal}; }
.vpx-dot-violet { background-color: ${violet}; }
.vpx-dot-off { background-color: ${dot_off}; }
.vpx-body { padding: 16px 18px 4px 18px; border: none; }
.vpx-bg, .vpx-footer { background-color: ${bg}; }
scrolledwindow undershoot.top,
scrolledwindow undershoot.bottom { background-image: none; background-color: transparent; box-shadow: none; }
.vpx-card {
   background-color: ${card_bg};
   border: 1px solid ${card_border};
   border-left: 3px solid ${amber};
   border-radius: 10px;
   padding: 10px 14px 12px 14px;
}
.vpx-card-alt { border-left-color: ${teal}; }
.vpx-section { color: ${section}; font-size: 11px; font-weight: 700; letter-spacing: 2px; }
.vpx-text { color: ${text}; font-size: 13px; }
.vpx-dim { color: ${dim}; font-size: 12px; }
.vpx-badge-sm { font-size: 9px; }
.vpx-badge {
   background-color: ${amber};
   color: #191524;
   font-size: 11px;
   font-weight: 800;
   border-radius: 50%;
   padding: 0;
}
.vpx-key {
   background-color: ${key_bg};
   color: ${key_fg};
   font-family: monospace;
   font-size: 12px;
   border: 1px solid ${key_border};
   border-bottom: 3px solid ${key_shadow};
   border-radius: 6px;
   padding: 1px 8px;
}
.vpx-sep { background-color: ${card_border}; min-height: 1px; }
button.vpx-btn {
   background-image: none;
   background-color: ${btn_bg};
   color: ${btn_fg};
   border: 1px solid ${btn_border};
   border-radius: 17px;
   padding: 7px 22px;
   font-size: 13px;
   box-shadow: none;
   text-shadow: none;
}
button.vpx-btn:hover {
   background-color: ${btn_hover};
   color: ${btn_hover_fg};
   border-color: ${btn_hover_border};
}
button.vpx-primary {
   background-image: none;
   background-color: ${amber};
   color: #17131f;
   border: 1px solid ${amber};
   border-radius: 17px;
   padding: 7px 26px;
   font-size: 13px;
   font-weight: 700;
   box-shadow: none;
   text-shadow: none;
}
button.vpx-primary:hover { background-color: #ffc247; border-color: #ffc247; color: #17131f; }
button.vpx-quit { color: ${quit_fg}; border-color: ${quit_border}; }
button.vpx-quit:hover {
   color: ${quit_hover_fg};
   border-color: ${red};
   background-color: ${quit_hover_bg};
}
window.vpx-splash {
   background-image: linear-gradient(160deg, ${header_a} 0%, ${header_b} 55%, ${header_c} 100%);
   border: 1px solid ${card_border};
   border-bottom: 3px solid ${amber};
}
.vpx-emblem {
   background-color: #071226;
   border: 2px solid rgba(240, 169, 31, 0.45);
   border-radius: 16px;
   padding: 6px;
}
.vpx-splash-title { color: #ffffff; font-size: 27px; font-weight: 800; letter-spacing: 1px; }
.vpx-splash-sub { color: ${amber}; font-size: 11px; font-weight: 700; letter-spacing: 6px; }
.vpx-dot-dim { background-color: #2b2542; }
.vpx-splash-bar trough { background-color: #241f38; border-radius: 4px; min-height: 7px; }
.vpx-splash-bar progress { background-color: ${amber}; border-radius: 4px; min-height: 7px; }
"""
)


def load_text(path):
    if not path:
        return sys.stdin.read()
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return handle.read()


def find_logo():
    here = os.path.dirname(os.path.abspath(__file__))
    roots = [
        here,
        os.path.dirname(here),
        os.path.join(here, os.pardir, "lib", "vpinball"),
        os.path.join(here, os.pardir, "share", "vpinball"),
        "/usr/lib/vpinball",
        "/usr/share/vpinball",
        "/usr/local/lib/vpinball",
    ]
    for root in roots:
        path = os.path.normpath(os.path.join(root, LOGO))
        if os.path.isfile(path):
            return path
    return ""


def parse_help(text):
    """Split the help text into a title and sections of blocks.

    A section is ("heading", blocks) where each block is one of
      ("items", [(number, text), ...])
      ("keys", [(key, description), ...])
      ("text", paragraph)
    """
    title = ""
    sections = []
    heading = None
    blocks = []
    lines = text.splitlines()
    index = 0

    def flush_section():
        if heading is not None or blocks:
            sections.append((heading or "", blocks[:]))
        del blocks[:]

    def is_heading(text):
        """A section title: written in capitals, short, without a full stop."""
        return (
            bool(text)
            and len(text) <= 70
            and text == text.upper()
            and any(char.isalpha() for char in text)
            and not text.endswith(".")
        )

    # the first line of the file names the window
    while index < len(lines) and not lines[index].strip():
        index += 1
    if index < len(lines) and not is_heading(lines[index].strip()):
        title = lines[index].strip()
        index += 1

    while index < len(lines):
        line = lines[index]
        underline = lines[index + 1] if index + 1 < len(lines) else ""
        stripped = line.strip()
        if RULES.match(line):
            index += 1
            continue
        if stripped and RULES.match(underline):
            flush_section()
            heading = stripped
            index += 2
            continue
        if not stripped:
            index += 1
            continue
        if (
            is_heading(stripped)
            and not NUMBERED.match(line)
            and not KEY_LINE.match(line)
        ):
            flush_section()
            heading = stripped
            index += 1
            continue
        match = NUMBERED.match(line)
        if match:
            number, body = int(match.group(1)), match.group(2).strip()
            index += 1
            while index < len(lines) and lines[index].strip() and not NUMBERED.match(lines[index]):
                if KEY_LINE.match(lines[index]) or RULES.match(lines[index]):
                    break
                body += " " + lines[index].strip()
                index += 1
            items = blocks[-1][1] if blocks and blocks[-1][0] == "items" else None
            if items is None:
                blocks.append(("items", []))
                items = blocks[-1][1]
            items.append((number, re.sub(r"\s+", " ", body)))
            continue
        match = KEY_LINE.match(line)
        if match:
            key, desc = match.group(1).strip(), match.group(2).strip()
            keys = blocks[-1][1] if blocks and blocks[-1][0] == "keys" else None
            if keys is None:
                blocks.append(("keys", []))
                keys = blocks[-1][1]
            keys.append((key, desc))
            index += 1
            # an indented line without dots continues the description
            while index < len(lines):
                follow = lines[index]
                if not follow.strip() or KEY_LINE.match(follow) or NUMBERED.match(follow):
                    break
                if RULES.match(follow) or not follow.startswith(" "):
                    break
                keys[-1] = (keys[-1][0], keys[-1][1] + "\n" + follow.strip())
                index += 1
            continue
        paragraph = stripped
        index += 1
        while index < len(lines):
            follow = lines[index]
            if not follow.strip() or KEY_LINE.match(follow) or NUMBERED.match(follow):
                break
            if RULES.match(follow):
                break
            # a line that closes a sentence starts a new one when the next
            # line begins a fresh statement: keeps short lists readable
            if paragraph.endswith((".", ":", "!", "?", "»", "’")):
                break
            paragraph += " " + follow.strip()
            index += 1
        blocks.append(("text", paragraph))
    flush_section()
    return title, sections


def prefers_dark():
    """Follow the desktop theme, unless VPINBALL_HELP_THEME says otherwise."""
    choice = os.environ.get("VPINBALL_HELP_THEME", "").strip().lower()
    if choice in ("dark", "light"):
        return choice == "dark"
    try:
        import gi

        gi.require_version("Gtk", "3.0")
        from gi.repository import Gtk

        settings = Gtk.Settings.get_default()
        if settings is None:
            return True
        name = (settings.get_property("gtk-theme-name") or "").lower()
        if "dark" in name:
            return True
        return bool(settings.get_property("gtk-application-prefer-dark-theme"))
    except Exception:
        return True


class Theme:
    """Palette and stylesheet shared by the intro card and the help window."""

    def __init__(self, Gtk, Gdk, GdkPixbuf):
        self.Gtk = Gtk
        self.Gdk = Gdk
        self.GdkPixbuf = GdkPixbuf
        self.palette = PALETTES["dark" if prefers_dark() else "light"]
        provider = Gtk.CssProvider()
        provider.load_from_data(CSS_TEMPLATE.substitute(self.palette).encode())
        screen = Gdk.Screen.get_default()
        if screen is not None:
            Gtk.StyleContext.add_provider_for_screen(
                screen, provider, Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION
            )


class HelpWindow:
    def __init__(self, text, title, theme):
        Gtk = theme.Gtk
        self.Gtk = Gtk
        self.Gdk = theme.Gdk
        self.GdkPixbuf = theme.GdkPixbuf
        self.logo = find_logo()

        text_title, sections = parse_help(text)
        self.dialog = Gtk.Dialog(title=title, modal=True)
        self.dialog.get_style_context().add_class("vpx-window")
        self.dialog.set_default_size(780, 720)
        self.dialog.set_position(Gtk.WindowPosition.CENTER)

        area = self.dialog.get_content_area()
        area.set_spacing(0)
        area.get_style_context().add_class("vpx-bg")
        area.pack_start(self.build_header(text_title), False, False, 0)
        area.pack_start(self.build_body(sections), True, True, 0)
        area.pack_start(self.build_actions(), False, False, 0)

        self.dialog.connect("key-press-event", self.on_key)

    # -- widgets ---------------------------------------------------------
    def label(self, text, style, wrap=True, markup=False):
        Gtk = self.Gtk
        label = Gtk.Label(label=text)
        label.get_style_context().add_class(style)
        label.set_xalign(0.0)
        if markup:
            label.set_markup(text)
        if wrap:
            label.set_line_wrap(True)
            label.set_line_wrap_mode(2)  # Pango.WrapMode.WORD_CHAR
        return label

    def dots(self):
        """A row of playfield inserts, the last ones switched off."""
        Gtk = self.Gtk
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=5)
        row.set_valign(Gtk.Align.CENTER)
        for name in ("amber", "red", "teal", "violet"):
            dot = Gtk.Label()
            dot.get_style_context().add_class("vpx-dot")
            dot.get_style_context().add_class("vpx-dot-" + name)
            row.pack_start(dot, False, False, 0)
        for _ in range(3):
            dot = Gtk.Label()
            dot.get_style_context().add_class("vpx-dot")
            dot.get_style_context().add_class("vpx-dot-off")
            row.pack_start(dot, False, False, 0)
        return row

    def build_header(self, text_title):
        Gtk, GdkPixbuf = self.Gtk, self.GdkPixbuf
        header = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=16)
        header.get_style_context().add_class("vpx-header")

        if self.logo:
            try:
                pixbuf = GdkPixbuf.Pixbuf.new_from_file_at_scale(self.logo, 62, 62, True)
                image = Gtk.Image.new_from_pixbuf(pixbuf)
                image.set_valign(Gtk.Align.CENTER)
                header.pack_start(image, False, False, 0)
            except Exception:  # unreadable image: keep the text only
                pass

        titles = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=1)
        titles.set_valign(Gtk.Align.CENTER)
        main, _, sub = text_title.partition("—")
        main = main.strip() or "Visual Pinball X"
        titles.pack_start(self.label(main, "vpx-title", wrap=False), False, False, 0)
        titles.pack_start(
            self.label((sub.strip() or "Aide rapide").upper(), "vpx-sub", wrap=False),
            False,
            False,
            0,
        )
        header.pack_start(titles, True, True, 0)
        header.pack_end(self.dots(), False, False, 0)
        return header

    def build_body(self, sections):
        Gtk = self.Gtk
        scroller = Gtk.ScrolledWindow()
        scroller.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC)
        scroller.set_shadow_type(Gtk.ShadowType.NONE)
        scroller.get_style_context().add_class("vpx-body")

        column = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=10)
        column.set_margin_top(14)
        column.set_margin_bottom(14)
        column.set_margin_start(16)
        column.set_margin_end(16)
        for number, (heading, blocks) in enumerate(sections):
            column.pack_start(self.build_card(heading, blocks, number), False, False, 0)
        scroller.add(column)
        return scroller

    def build_card(self, heading, blocks, number):
        Gtk = self.Gtk
        card = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=7)
        card.get_style_context().add_class("vpx-card")
        if heading.upper().startswith(("TOUCHES", "TABLE DÉMO", "ÉDITEUR")):
            card.get_style_context().add_class("vpx-card-alt")
        if heading:
            card.pack_start(self.label(heading.upper(), "vpx-section", wrap=False), False, False, 0)
        for kind, payload in blocks:
            if kind == "items":
                for item_number, body in payload:
                    card.pack_start(self.item_row(item_number, body), False, False, 0)
            elif kind == "keys":
                grid = Gtk.Grid()
                grid.set_column_spacing(14)
                grid.set_row_spacing(5)
                for row, (key, desc) in enumerate(payload):
                    cap = self.label(key, "vpx-key", wrap=False)
                    cap.set_valign(Gtk.Align.START)
                    grid.attach(cap, 0, row, 1, 1)
                    grid.attach(self.label(desc, "vpx-text"), 1, row, 1, 1)
                card.pack_start(grid, False, False, 0)
            else:
                card.pack_start(self.label(payload, "vpx-text"), False, False, 0)
        return card

    def item_row(self, number, body):
        Gtk = self.Gtk
        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10)
        badge = self.label(str(number), "vpx-badge", wrap=False)
        if number > 9:
            badge.get_style_context().add_class("vpx-badge-sm")
        badge.set_valign(Gtk.Align.START)
        badge.set_xalign(0.5)
        badge.set_yalign(0.5)
        badge.set_size_request(23, 23)
        row.pack_start(badge, False, False, 0)
        row.pack_start(self.label(body, "vpx-text"), True, True, 0)
        return row

    def build_actions(self):
        Gtk = self.Gtk
        sep = Gtk.Box()
        sep.get_style_context().add_class("vpx-sep")
        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        box.get_style_context().add_class("vpx-footer")
        box.pack_start(sep, False, False, 0)

        row = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=10)
        row.set_border_width(12)
        row.set_margin_start(8)
        row.set_margin_end(12)
        hint = self.label("Touches modifiables en jeu (F12)", "vpx-dim", wrap=False)
        hint.set_valign(Gtk.Align.CENTER)
        row.pack_start(hint, True, True, 0)

        quit_button = self.button("Quitter", "vpx-quit", Gtk.ResponseType.CANCEL)
        editor_button = self.button("Éditeur", "", RESPONSE_EDITOR)
        play_button = self.button("Continuer", "vpx-primary", Gtk.ResponseType.OK)
        play_button.set_can_default(True)
        for widget in (quit_button, editor_button, play_button):
            row.pack_end(widget, False, False, 0)
        box.pack_start(row, False, False, 0)
        self.play_button = play_button
        return box

    def button(self, text, extra, response):
        Gtk = self.Gtk
        button = Gtk.Button(label=text)
        button.get_style_context().add_class("vpx-btn")
        if extra:
            button.get_style_context().add_class(extra)
        button.connect("clicked", lambda _widget: self.dialog.response(response))
        return button

    # -- behaviour -------------------------------------------------------
    def on_key(self, _widget, event):
        if event.keyval == self.Gdk.KEY_Escape:
            self.dialog.response(self.Gtk.ResponseType.CANCEL)
            return True
        return False

    def run(self):
        Gtk = self.Gtk
        self.dialog.show_all()
        self.play_button.grab_default()
        self.play_button.grab_focus()
        response = self.dialog.run()
        self.dialog.destroy()
        if response == RESPONSE_EDITOR:
            return 10
        if response in (Gtk.ResponseType.OK, Gtk.ResponseType.ACCEPT):
            return 0
        return 1


SPLASH_SECONDS = 0.9


def splash_seconds():
    """How long the intro card stays up; 0 skips it (VPINBALL_SPLASH*)."""
    if os.environ.get("VPINBALL_SPLASH", "").strip().lower() in ("0", "off", "no"):
        return 0.0
    raw = os.environ.get("VPINBALL_SPLASH_MS", "").strip()
    if raw.isdigit():
        return max(0.0, int(raw) / 1000.0)
    return SPLASH_SECONDS


class Splash:
    """Intro card shown while the desktop finishes starting the windows.

    The lamps of the playfield run in chase and the bar pulses, so the wait
    reads as an attract mode instead of a frozen screen. A click or a key
    closes it at once.
    """

    LAMP_COLORS = ("amber", "red", "teal", "violet")

    def __init__(self, theme):
        Gtk = theme.Gtk
        self.Gtk = Gtk
        self.skipped = False
        self.step = -1

        self.window = Gtk.Window(type=Gtk.WindowType.TOPLEVEL)
        self.window.get_style_context().add_class("vpx-splash")
        self.window.set_decorated(False)
        self.window.set_resizable(False)
        self.window.set_position(Gtk.WindowPosition.CENTER)
        self.window.set_keep_above(True)
        self.window.set_skip_taskbar_hint(True)
        self.window.set_default_size(540, 352)
        self.window.connect("destroy", self.on_dismiss)
        self.window.connect("key-press-event", self.on_dismiss)
        self.window.connect("button-press-event", self.on_dismiss)

        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=8)
        box.set_border_width(24)
        self.window.add(box)

        logo = find_logo()
        if logo:
            try:
                pixbuf = theme.GdkPixbuf.Pixbuf.new_from_file_at_scale(logo, 92, 92, True)
                image = Gtk.Image.new_from_pixbuf(pixbuf)
                # the logo carries its own dark background: a rounded frame in
                # the same colour turns it into the emblem of the machine
                emblem = Gtk.Box()
                emblem.get_style_context().add_class("vpx-emblem")
                emblem.set_halign(Gtk.Align.CENTER)
                emblem.add(image)
                box.pack_start(emblem, False, False, 0)
            except Exception:  # unreadable image: the card still works
                pass

        title = Gtk.Label(label="Visual Pinball X")
        title.get_style_context().add_class("vpx-splash-title")
        box.pack_start(title, False, False, 0)
        subtitle = Gtk.Label(label="Linux")
        subtitle.get_style_context().add_class("vpx-splash-sub")
        box.pack_start(subtitle, False, False, 0)

        lamps = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=9)
        lamps.set_halign(Gtk.Align.CENTER)
        lamps.set_margin_top(14)
        lamps.set_margin_bottom(16)
        self.lamps = []
        for index in range(9):
            lamp = Gtk.Label()
            context = lamp.get_style_context()
            context.add_class("vpx-dot")
            context.add_class("vpx-dot-%s" % self.LAMP_COLORS[index % len(self.LAMP_COLORS)])
            context.add_class("vpx-dot-dim")
            lamps.pack_start(lamp, False, False, 0)
            self.lamps.append(lamp)
        box.pack_start(lamps, False, False, 0)

        self.bar = Gtk.ProgressBar()
        self.bar.set_pulse_step(0.1)
        self.bar.set_size_request(320, -1)
        self.bar.get_style_context().add_class("vpx-splash-bar")
        bar_row = Gtk.Box()
        bar_row.set_halign(Gtk.Align.CENTER)
        bar_row.add(self.bar)
        box.pack_start(bar_row, False, False, 0)

        status = Gtk.Label(label="Préparation des tables…")
        status.get_style_context().add_class("vpx-dim")
        status.set_margin_top(6)
        box.pack_start(status, False, False, 0)

    def on_dismiss(self, *_args):
        self.skipped = True
        return True

    def paint(self, step):
        """Light a group of lamps that runs along the row."""
        if step == self.step:
            return
        self.step = step
        for index, lamp in enumerate(self.lamps):
            lit = (index - step) % len(self.lamps) < 3
            context = lamp.get_style_context()
            if lit:
                context.remove_class("vpx-dot-dim")
            else:
                context.add_class("vpx-dot-dim")
        self.bar.pulse()

    def show(self):
        self.window.show_all()
        self.paint(0)

    def wait(self, seconds):
        """Keep the card up for a while, without freezing the window."""
        Gtk = self.Gtk
        start = time.monotonic()
        deadline = start + max(0.0, seconds)
        while not self.skipped and time.monotonic() < deadline:
            while Gtk.events_pending():
                Gtk.main_iteration_do(False)
            elapsed = time.monotonic() - start
            self.paint(int(elapsed / 0.12))
            time.sleep(0.01)
        while Gtk.events_pending():
            Gtk.main_iteration_do(False)

    def close(self):
        self.window.destroy()


def run_dialog(text, title):
    try:
        import gi

        gi.require_version("Gtk", "3.0")
        gi.require_version("Gdk", "3.0")
        gi.require_version("GdkPixbuf", "2.0")
    except (ImportError, ValueError) as exc:  # GTK not available
        print("help: %s" % exc, file=sys.stderr)
        return 3

    try:
        from gi.repository import Gdk, GdkPixbuf, Gtk

        theme = Theme(Gtk, Gdk, GdkPixbuf)
        seconds = splash_seconds()
        splash = Splash(theme) if seconds > 0 else None
        started = time.monotonic()
        if splash is not None:
            # a few frames first, so the card is on screen before the help
            # window is built (building it freezes the loop for ~0.5 s)
            splash.show()
            splash.wait(min(0.2, seconds))
        window = HelpWindow(text, title, theme)
        if splash is not None:
            splash.wait(seconds - (time.monotonic() - started))
            splash.close()
        return window.run()
    except Exception as exc:  # never block the launcher on this window
        print("help: %s" % exc, file=sys.stderr)
        return 3


def main(argv):
    parser = argparse.ArgumentParser(description="Visual Pinball quick help")
    parser.add_argument("--file", help="help text file (stdin when omitted)")
    parser.add_argument("--title", default="Visual Pinball X — Aide")
    args = parser.parse_args(argv)

    try:
        text = load_text(args.file)
    except OSError as exc:
        print("help: %s" % exc, file=sys.stderr)
        return 2

    return run_dialog(text, args.title)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
