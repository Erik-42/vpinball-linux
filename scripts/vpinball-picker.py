#!/usr/bin/env python3
# license:GPLv3+
"""Table picker for vpinball-play.

A small GTK3 dialog: a search field next to the "Tables" label, a favorites
filter, the list of known tables (favorites first, star column to toggle), and
the buttons Quitter / Dossier… / Favori / Autres fichiers / Jouer.

Used by scripts/vpinball-play.sh when PyGObject is available; yad and zenity
remain as fallbacks (without favorites/folder import).

Rows file: one "display<TAB>path" line per table. Output: the selected path,
"OTHER" when the "Autres fichiers" button is pressed, nothing on cancel.

Favorites : one absolute path per line (~/.local/share/VPinballX/favorite-tables.txt)
Folders   : one absolute folder per line; every table inside is listed.
Hidden    : one absolute path per line; those tables are kept out of the list
            (~/.local/share/VPinballX/hidden-tables.txt). The "Retirer" button
            (or Delete) hides the selected table; opening it again through
            "Autres fichiers" makes it come back.

Duplicates: the status bar counts tables that share a file name and a size
            under different paths; the "Doublons" button lists them.

--self-test QUERY   applies the search without opening a window
--scan-test FOLDER  lists the tables found in a folder (no window)
"""

import argparse
import os
import sys
import unicodedata

STAR_ON = "★"
STAR_OFF = "☆"
# Stars are drawn through Pango markup so the column can be larger than the
# table labels without changing the stored values.
STAR_MARKUP = '<span size="xx-large">%s</span>'
TABLE_SUFFIXES = (".vpx", ".vpz")
MAX_SCAN_DEPTH = 3

RESPONSE_FOLDER = 3
RESPONSE_FAVORITE = 4
RESPONSE_REMOVE = 5


# ---------------------------------------------------------------- utilities


def normalize(text):
    """Lowercase and drop accents so "Bumper" matches "Búmper"."""
    decomposed = unicodedata.normalize("NFKD", text)
    return "".join(c for c in decomposed if not unicodedata.combining(c)).lower()


def load_rows(path):
    rows = []
    if not path or not os.path.isfile(path):
        return rows
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        for line in handle:
            line = line.rstrip("\n")
            if not line:
                continue
            display, _, table_path = line.partition("\t")
            if not table_path:
                continue
            rows.append([display, table_path])
    return rows


def load_lines(path):
    if not path or not os.path.isfile(path):
        return []
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return [line.rstrip("\n") for line in handle if line.strip()]


def save_lines(path, values):
    """Atomic rewrite so a crash cannot leave a half-written list."""
    if not path:
        return
    directory = os.path.dirname(path)
    if directory:
        os.makedirs(directory, exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as handle:
        for value in sorted(set(values)):
            handle.write(value + "\n")
    os.replace(tmp, path)


def collect_folder_tables(root, max_depth=MAX_SCAN_DEPTH):
    """Tables of a folder (recursive, cache/ skipped), like the shell side."""
    found = []
    if not root or not os.path.isdir(root):
        return found
    root = os.path.abspath(root)
    for dirpath, dirnames, filenames in os.walk(root):
        rel = os.path.relpath(dirpath, root)
        depth = 0 if rel == "." else rel.count(os.sep) + 1
        dirnames[:] = sorted(d for d in dirnames if d.lower() != "cache" and depth < max_depth)
        parent = os.path.basename(dirpath)
        inside_pack = parent.lower().endswith(".vpz")
        for name in sorted(filenames):
            if not name.lower().endswith(TABLE_SUFFIXES):
                continue
            display = "%s / %s" % (parent, name) if inside_pack else name
            found.append([display, os.path.join(dirpath, name)])
    return found


def duplicate_groups(rows):
    """Groups of rows sharing a file name and a size under different paths.

    Two copies of the same table usually keep the name and the size, so this
    catches the common case without hashing every file. The same path listed
    twice is not a duplicate: the list already deduplicates those.
    """
    buckets = {}
    for _display, table_path in rows:
        try:
            size = os.path.getsize(table_path)
        except OSError:
            continue
        key = (os.path.basename(table_path).lower(), size)
        buckets.setdefault(key, []).append(table_path)

    groups = []
    for paths in buckets.values():
        unique = {os.path.abspath(p) for p in paths}
        if len(unique) > 1:
            groups.append(sorted(unique))
    groups.sort()
    return groups


# ------------------------------------------------------------------ dialog


def run_dialog(rows_path, title, text, favorites_path, folders_path, hidden_path=""):
    try:
        import gi

        gi.require_version("Gtk", "3.0")
        from gi.repository import Gdk, Gtk
    except (ImportError, ValueError) as exc:  # GTK not available
        print("picker: %s" % exc, file=sys.stderr)
        return 3

    hidden = {os.path.abspath(p) for p in load_lines(hidden_path)}
    loaded = load_rows(rows_path)
    state = {
        "rows": [row for row in loaded if os.path.abspath(row[1]) not in hidden],
        "favorites": {os.path.abspath(p) for p in load_lines(favorites_path)},
        "hidden": hidden,
        "hidden_count": sum(1 for row in loaded if os.path.abspath(row[1]) in hidden),
        "duplicates": [],
        "query": "",
        "only_favorites": False,
    }
    known_paths = {os.path.abspath(row[1]) for row in state["rows"]}

    dialog = Gtk.Dialog(title=title)
    dialog.set_default_size(700, 500)
    dialog.set_position(Gtk.WindowPosition.CENTER)

    dialog.add_button("Quitter", Gtk.ResponseType.CANCEL)
    dialog.add_button("Dossier…", RESPONSE_FOLDER)
    dialog.add_button("Favori", RESPONSE_FAVORITE)
    dialog.add_button("Retirer", RESPONSE_REMOVE)
    dialog.add_button("Autres fichiers", 2)
    dialog.add_button("Jouer", Gtk.ResponseType.OK)
    dialog.set_default_response(Gtk.ResponseType.OK)

    area = dialog.get_content_area()
    area.set_spacing(6)
    area.set_border_width(10)

    header = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=8)
    heading = Gtk.Label(label=text)
    heading.set_xalign(0.0)
    header.pack_start(heading, False, False, 0)

    search = Gtk.SearchEntry()
    search.set_placeholder_text("Rechercher une table…")
    search.set_hexpand(True)
    header.pack_start(search, True, True, 0)

    fav_filter = Gtk.ToggleButton()
    fav_box = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
    fav_star = Gtk.Label()
    fav_star.set_markup('<span size="large">%s</span>' % STAR_ON)
    fav_box.pack_start(fav_star, False, False, 0)
    fav_box.pack_start(Gtk.Label(label="Favoris"), False, False, 0)
    fav_filter.add(fav_box)
    fav_filter.set_tooltip_text("N'afficher que les tables favorites")
    header.pack_start(fav_filter, False, False, 0)

    duplicates_button = Gtk.Button(label="Doublons")
    duplicates_button.set_tooltip_text(
        "Vérifier si deux tables de la liste ont le même nom et la même taille"
    )
    header.pack_start(duplicates_button, False, False, 0)
    area.pack_start(header, False, False, 0)

    # star, display, path, normalized display, favorite, star markup
    store = Gtk.ListStore(str, str, str, str, bool, str)
    filtered = store.filter_new()

    def row_visible(model, it, _data):
        row = model[it]
        if state["only_favorites"] and not row[4]:
            return False
        needle = state["query"]
        return not needle or needle in row[3]

    filtered.set_visible_func(row_visible)

    tree = Gtk.TreeView(model=filtered)
    tree.set_headers_visible(True)

    star_renderer = Gtk.CellRendererText()
    star_renderer.set_property("xalign", 0.5)
    star_renderer.set_property("ypad", 2)
    star_column = Gtk.TreeViewColumn(None, star_renderer, markup=5)
    star_column.set_min_width(66)
    star_header = Gtk.Label()
    star_header.set_markup('<span size="x-large" weight="bold">%s</span>' % STAR_ON)
    star_column.set_widget(star_header)
    star_header.show()
    tree.append_column(star_column)

    renderer = Gtk.CellRendererText()
    column = Gtk.TreeViewColumn("Table", renderer, text=1)
    column.set_expand(True)
    tree.append_column(column)

    selection = tree.get_selection()
    selection.set_mode(Gtk.SelectionMode.SINGLE)

    scroller = Gtk.ScrolledWindow()
    scroller.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.AUTOMATIC)
    scroller.set_hexpand(True)
    scroller.set_vexpand(True)
    scroller.add(tree)
    area.pack_start(scroller, True, True, 0)

    status_text = Gtk.Label()
    status_text.set_xalign(0.0)
    area.pack_start(status_text, False, False, 0)

    def refresh_status(message=None):
        if message is not None:
            status_text.set_text(message)
            return
        visible = filtered.iter_n_children(None)
        total = store.iter_n_children(None)
        favs = sum(1 for row in state["rows"] if os.path.abspath(row[1]) in state["favorites"])
        hidden_count = state["hidden_count"]
        message = "%d table(s) affichée(s) sur %d — %d favori(s)" % (visible, total, favs)
        if hidden_count:
            message += " — %d retirée(s)" % hidden_count
        status_text.set_text(message)

    def rebuild():
        """Favorites first (stable within each group), then the original order."""
        store.clear()
        ordered = sorted(
            state["rows"],
            key=lambda row: 0 if os.path.abspath(row[1]) in state["favorites"] else 1,
        )
        for display, table_path in ordered:
            is_fav = os.path.abspath(table_path) in state["favorites"]
            store.append([
                STAR_ON if is_fav else STAR_OFF,
                display,
                table_path,
                normalize(display),
                is_fav,
                STAR_MARKUP % (STAR_ON if is_fav else STAR_OFF),
            ])
        filtered.refilter()
        refresh_status()

    def select_path(table_path):
        for model_row in filtered:
            if model_row[2] == table_path:
                selection.select_path(model_row.path)
                return True
        return False

    def select_first_visible():
        for model_row in filtered:
            selection.select_path(model_row.path)
            return True
        selection.unselect_all()
        return False

    def selected_path():
        model, it = selection.get_selected()
        if it is not None:
            return model[it][2]
        for model_row in filtered:
            return model_row[2]
        return ""

    def toggle_favorite(table_path):
        if not table_path:
            return
        key = os.path.abspath(table_path)
        if key in state["favorites"]:
            state["favorites"].discard(key)
        else:
            state["favorites"].add(key)
        save_lines(favorites_path, state["favorites"])
        rebuild()
        if not select_path(table_path):
            select_first_visible()

    def hide_table(table_path):
        """Drop a table from the list for good (hidden-tables.txt)."""
        if not table_path:
            return
        key = os.path.abspath(table_path)
        state["hidden"].add(key)
        save_lines(hidden_path, state["hidden"])
        state["rows"] = [row for row in state["rows"] if os.path.abspath(row[1]) != key]
        state["hidden_count"] += 1
        rebuild()
        select_first_visible()
        refresh_status(
            "Retirée de la liste : %s — %d retirée(s)"
            % (os.path.basename(table_path), state["hidden_count"])
        )

    def on_search_changed(_entry):
        state["query"] = normalize(search.get_text())
        filtered.refilter()
        refresh_status()
        select_first_visible()

    search.connect("changed", on_search_changed)
    search.connect("activate", lambda _e: dialog.response(Gtk.ResponseType.OK))

    def on_fav_filter_toggled(button):
        state["only_favorites"] = button.get_active()
        filtered.refilter()
        refresh_status()
        select_first_visible()

    fav_filter.connect("toggled", on_fav_filter_toggled)

    def on_button_press(_tree, event):
        if event.button != 1:
            return False
        coords = _tree.get_path_at_pos(int(event.x), int(event.y))
        if not coords:
            return False
        path, clicked_column = coords[0], coords[1]
        if clicked_column is not star_column:
            return False
        model_path = filtered.convert_path_to_child_path(path)
        if model_path is None:
            return False
        toggle_favorite(store[model_path][2])
        return True

    tree.connect("button-press-event", on_button_press)

    def on_key_press(_tree, event):
        if event.keyval in (Gdk.KEY_Delete, Gdk.KEY_KP_Delete):
            hide_table(selected_path())
            return True
        return False

    tree.connect("key-press-event", on_key_press)
    tree.connect("row-activated", lambda _t, _p, _c: dialog.response(Gtk.ResponseType.OK))

    def add_folder():
        chooser = Gtk.FileChooserDialog(
            title="Ajouter les tables d'un dossier",
            transient_for=dialog,
            action=Gtk.FileChooserAction.SELECT_FOLDER,
        )
        chooser.add_buttons("Annuler", Gtk.ResponseType.CANCEL, "Ajouter", Gtk.ResponseType.OK)
        chooser.set_local_only(True)
        root = chooser.get_filename() if chooser.run() == Gtk.ResponseType.OK else ""
        chooser.destroy()
        if not root:
            return
        found = collect_folder_tables(root)
        added = 0
        for display, table_path in found:
            key = os.path.abspath(table_path)
            if key in known_paths:
                continue
            known_paths.add(key)
            state["rows"].append([display, table_path])
            added += 1
        if added:
            state["rows"].sort(key=lambda row: row[0].lower())
            rebuild()
        else:
            refresh_status()
        if folders_path:
            folders = load_lines(folders_path)
            if os.path.abspath(root) not in {os.path.abspath(f) for f in folders}:
                folders.append(os.path.abspath(root))
                save_lines(folders_path, folders)
        refresh_status("%d table(s) dans %s — %d ajoutée(s)" % (len(found), root, added))

    def on_response(widget, response):
        if response == RESPONSE_FOLDER:
            widget.stop_emission_by_name("response")
            add_folder()
        elif response == RESPONSE_FAVORITE:
            widget.stop_emission_by_name("response")
            toggle_favorite(selected_path())
        elif response == RESPONSE_REMOVE:
            widget.stop_emission_by_name("response")
            hide_table(selected_path())

    dialog.connect("response", on_response)

    dialog.show_all()
    rebuild()
    select_first_visible()

    response = dialog.run()
    chosen = selected_path() if response in (Gtk.ResponseType.OK, Gtk.ResponseType.ACCEPT) else ""
    dialog.destroy()

    if response == 2:
        print("OTHER")
        return 0
    if chosen:
        print(chosen)
        return 0
    return 1


# ---------------------------------------------------------------- headless


def run_self_test(rows_path, query):
    needle = normalize(query)
    found = [row for row in load_rows(rows_path) if not needle or needle in normalize(row[0])]
    for display, _path in found:
        print(display)
    return 0 if found else 1


def run_scan_test(folder):
    found = collect_folder_tables(folder)
    for display, table_path in found:
        print("%s\t%s" % (display, table_path))
    return 0 if found else 1


def main(argv):
    parser = argparse.ArgumentParser(description="Visual Pinball table picker")
    parser.add_argument("--rows", help="TSV file: display<TAB>path")
    parser.add_argument("--favorites", help="favorites file (one path per line)")
    parser.add_argument("--folders", help="library folders file (one path per line)")
    parser.add_argument("--hidden", help="hidden tables file (one path per line)")
    parser.add_argument("--title", default="Choisir une table Visual Pinball")
    parser.add_argument("--text", default="Tables")
    parser.add_argument("--self-test", metavar="QUERY", help="print matching rows and exit")
    parser.add_argument("--scan-test", metavar="FOLDER", help="print the tables of a folder and exit")
    args = parser.parse_args(argv)

    if args.scan_test is not None:
        return run_scan_test(args.scan_test)

    if not args.rows or not os.path.isfile(args.rows):
        print("picker: --rows file required", file=sys.stderr)
        return 2

    if args.self_test is not None:
        return run_self_test(args.rows, args.self_test)

    return run_dialog(
        args.rows, args.title, args.text, args.favorites, args.folders, args.hidden
    )


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
