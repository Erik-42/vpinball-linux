#!/usr/bin/env python3
# license:GPLv3+
"""Help window of vpinball-play.

Shows the quick help text with three buttons at the bottom: Continuer (play),
Éditeur (open the table editor) and Quitter. The aim is to reach the editor
without leaving the play entry point.

Exit codes, used by scripts/vpinball-play.sh:
  0  continue to the table list
  1  quit
  10 open the editor (vpinball -LiveEdit)
  3  GTK unavailable (the caller falls back to zenity / yad / kdialog)
"""

import argparse
import sys

RESPONSE_EDITOR = 10


def load_text(path):
    if not path:
        return sys.stdin.read()
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return handle.read()


def run_dialog(text, title):
    try:
        import gi

        gi.require_version("Gtk", "3.0")
        from gi.repository import Gtk
    except (ImportError, ValueError) as exc:  # GTK not available
        print("help: %s" % exc, file=sys.stderr)
        return 3

    dialog = Gtk.Dialog(title=title)
    dialog.set_default_size(680, 640)
    dialog.set_position(Gtk.WindowPosition.CENTER)
    dialog.add_button("Quitter", Gtk.ResponseType.CANCEL)
    dialog.add_button("Éditeur", RESPONSE_EDITOR)
    dialog.add_button("Continuer", Gtk.ResponseType.OK)
    dialog.set_default_response(Gtk.ResponseType.OK)

    area = dialog.get_content_area()
    area.set_border_width(8)

    view = Gtk.TextView()
    view.set_editable(False)
    view.set_cursor_visible(False)
    view.set_monospace(True)
    view.set_wrap_mode(Gtk.WrapMode.WORD)
    view.set_left_margin(8)
    view.set_right_margin(8)
    view.set_top_margin(6)
    view.set_bottom_margin(6)
    view.get_buffer().set_text(text)

    scroller = Gtk.ScrolledWindow()
    scroller.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.AUTOMATIC)
    scroller.add(view)
    area.pack_start(scroller, True, True, 0)

    dialog.show_all()
    response = dialog.run()
    dialog.destroy()

    if response == RESPONSE_EDITOR:
        return 10
    if response in (Gtk.ResponseType.OK, Gtk.ResponseType.ACCEPT):
        return 0
    return 1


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
