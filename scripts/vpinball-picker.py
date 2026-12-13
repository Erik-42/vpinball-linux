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

Duplicates: tables sharing a file name and a size under different paths are
            checked automatically — at start-up and after each addition — and
            the status bar counts them. When new ones appear, a warning lists
            the groups with their full paths.

Memory    : "$VPINBALL_TABLE_MEMORY"/<md5 of the path> holds games.tsv (one
            line per played game) and a copy of the values the table saved
            through SaveValue (user/VPReg.ini: credits, high scores, …).
            The "Infos" button shows them for the selected table.

Scores    : the "Highscore" and "Joueur" columns show the best score saved by
            the table and the name stored next to it. Both are guessed from the
            SaveValue rows of the table (key looking like a score / a player
            name), so a table that saves nothing shows a dash.

Years     : the year of the real machine is read from the parentheses of the
            table name ("Attack from Mars (Bally 1995).vpx" → 1995) and used by
            the "Flipper ancien / récent" sort orders.

--self-test QUERY   applies the search without opening a window
--scan-test FOLDER  lists the tables found in a folder (no window)
"""

import argparse
import datetime
import hashlib
import os
import re
import subprocess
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
RESPONSE_HELP = 6
# Exit code telling vpinball-play.sh to open the editor (vpinball -LiveEdit).
EXIT_EDITOR = 4

# List orders offered above the table list (id, label).
SORT_MODES = [
    ("default", "Défaut"),
    ("name", "Nom A→Z"),
    ("name-desc", "Nom Z→A"),
    ("date-desc", "Fichier récent"),
    ("date-asc", "Fichier ancien"),
    ("played", "Dernière partie"),
    ("games", "Nb parties"),
    ("year-asc", "Flipper ancien"),
    ("year-desc", "Flipper récent"),
]
DEFAULT_SORT = "default"
# Newest / most played first for these ones.
SORT_REVERSED = {"name-desc", "date-desc", "played", "games"}


# ---------------------------------------------------------------- utilities


def normalize(text):
    """Lowercase and drop accents so "Bumper" matches "Búmper"."""
    decomposed = unicodedata.normalize("NFKD", text)
    return "".join(c for c in decomposed if not unicodedata.combining(c)).lower()


# Keys used by tables to save their scores and the name of the player through
# SaveValue (VPReg.ini). Deliberately loose: a table that saves nothing simply
# shows no score instead of a wrong one.
SCORE_KEY_RE = re.compile(
    r"(high\s*-?\s*score|hi\s*-?\s*score|best\s*-?\s*score|hiscore|record|score|points)", re.I
)
NAME_KEY_RE = re.compile(r"(name|nom|player|joueur|initial|alias|who)", re.I)
YEAR_PAREN_RE = re.compile(r"[(\[]\s*[^)\]]*?(\d{4})[^)\]]*[)\]]")
YEAR_ANY_RE = re.compile(r"\b(1[89]\d{2}|20[0-2]\d)\b")
SCORE_MAX = 10**15


def parse_score(text):
    """Numeric value of a saved score ("1 234 567", "1.234.567" or "1234567")."""
    digits = "".join(c for c in text if c.isdigit())
    if not digits or len(digits) > 15:
        return None
    return int(digits)


def saved_score(values):
    """(highscore, player name) guessed from the SaveValue rows of a table."""
    best_score, best_key = None, ""
    for key, value in values:
        if not SCORE_KEY_RE.search(key):
            continue
        score = parse_score(value)
        if score is None or score <= 0 or score > SCORE_MAX:
            continue
        if best_score is None or score > best_score:
            best_score, best_key = score, key
    if best_score is None:
        return None, ""

    # The name saved next to the score usually carries the same index
    # (HighScore3 / Name3), otherwise a plain player name is used.
    suffix = re.search(r"(\d+)\s*$", best_key)
    best_name, best_rank = "", -1
    for key, value in values:
        if not NAME_KEY_RE.search(key):
            continue
        name = value.strip()
        if not name or name.isdigit() or len(name) > 24:
            continue
        key_suffix = re.search(r"(\d+)\s*$", key)
        if suffix is not None and key_suffix is not None:
            rank = 2 if key_suffix.group(1) == suffix.group(1) else 0
        else:
            rank = 1
        if rank > best_rank:
            best_name, best_rank = name, rank
    return best_score, best_name


def top_scores(values, limit=5):
    """Up to `limit` (score, player) pairs saved by the table, best first.

    Tables usually save a highscore table as HighScore1..5 with Name1..5, but a
    single HighScore / Player pair is common too: pair a score with the name
    carrying the same index, otherwise fall back to a plain saved name.
    """
    scores = []
    for key, value in values:
        if not SCORE_KEY_RE.search(key):
            continue
        score = parse_score(value)
        if score is None or score <= 0 or score > SCORE_MAX:
            continue
        match = re.search(r"(\d+)\s*$", key)
        scores.append((match.group(1) if match is not None else "", score))

    names, plain_names = {}, []
    for key, value in values:
        if not NAME_KEY_RE.search(key):
            continue
        name = value.strip()
        if not name or name.isdigit() or len(name) > 24:
            continue
        match = re.search(r"(\d+)\s*$", key)
        if match is not None:
            names.setdefault(match.group(1), name)
        else:
            plain_names.append(name)

    best = []
    seen = set()
    for suffix, score in sorted(scores, key=lambda item: item[1], reverse=True):
        if score in seen:
            continue
        seen.add(score)
        best.append((score, names.get(suffix, "") or (plain_names[0] if plain_names else "")))
        if len(best) == limit:
            break
    return best


def format_score(score):
    """Highscore as shown in the list ("1 234 567"), dash when unknown."""
    if score is None:
        return "—"
    return "{:,}".format(int(score)).replace(",", " ")


def table_year(text):
    """Year of the real machine, usually between parentheses in the name."""
    for pattern in (YEAR_PAREN_RE, YEAR_ANY_RE):
        for candidate in pattern.findall(text):
            year = int(candidate)
            if 1930 <= year <= 2035:
                return year
    return 0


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


def describe_size(path):
    """Human readable size, used in the duplicate warning."""
    try:
        size = float(os.path.getsize(path))
    except OSError:
        return "?"
    for unit in ("o", "Ko", "Mo"):
        if size < 1024:
            return ("%d %s" if unit == "o" else "%.1f %s") % (size, unit)
        size /= 1024.0
    return "%.1f Go" % size


def table_memory_key(path):
    """Folder name used by the shell: md5 of the resolved table path."""
    return hashlib.md5(os.path.realpath(path).encode("utf-8")).hexdigest()


def format_time(timestamp):
    try:
        return datetime.datetime.fromtimestamp(int(timestamp)).strftime("%d/%m/%Y %H:%M")
    except (ValueError, OSError, OverflowError):
        return "?"


def format_duration(seconds):
    seconds = int(seconds)
    if seconds < 60:
        return "%d s" % seconds
    minutes, rest = divmod(seconds, 60)
    if minutes < 60:
        return "%d min %02d s" % (minutes, rest)
    hours, minutes = divmod(minutes, 60)
    return "%d h %02d min" % (hours, minutes)


def read_reg_values(table_path, memory_folder):
    """Values the table saved through SaveValue: (source, [(key, value)]).

    The engine stores them in the table's user/VPReg.ini; the play script
    keeps a copy in the memory folder, used when the table is not mounted.
    """
    live = os.path.join(os.path.dirname(table_path), "user", "VPReg.ini")
    backup = os.path.join(memory_folder, "VPReg.ini") if memory_folder else ""
    source = live if os.path.isfile(live) else (backup if backup and os.path.isfile(backup) else "")
    if not source:
        return "", []

    sections = {}
    current = ""
    try:
        with open(source, "r", encoding="utf-8", errors="replace") as handle:
            for line in handle:
                line = line.rstrip("\n")
                if line.startswith("[") and line.endswith("]"):
                    current = line[1:-1].strip()
                    sections.setdefault(current, [])
                elif "=" in line and current:
                    key, _, value = line.partition("=")
                    sections[current].append((key.strip(), value.strip()))
    except OSError:
        return "", []

    def normalize_name(text):
        return "".join(c for c in text.lower() if c.isalnum())

    stem = normalize_name(os.path.splitext(os.path.basename(table_path))[0])
    match = ""
    for name in sections:
        if normalize_name(name) == stem:
            match = name
            break
    if not match and stem:
        for name in sections:
            normalized = normalize_name(name)
            if normalized and (normalized in stem or stem in normalized):
                match = name
                break

    if not match:
        # No section named like the table: showing another table's credits or
        # scores would be misleading, so report nothing for this one.
        return os.path.basename(source), []

    label = os.path.basename(source) + (" (section %s)" % match)
    return label, sections[match]


def memory_stats(memory_dir, table_path):
    """(games played, end of the last game) from the launcher journal."""
    if not memory_dir:
        return 0, 0
    journal = os.path.join(memory_dir, table_memory_key(table_path), "games.tsv")
    games = 0
    last = 0
    try:
        with open(journal, "r", encoding="utf-8", errors="replace") as handle:
            for line in handle:
                parts = line.split("\t")
                if not parts[0].strip():
                    continue
                games += 1
                try:
                    last = max(last, int(parts[0]))
                except ValueError:
                    continue
    except OSError:
        return 0, 0
    return games, last


def read_memory(memory_dir, table_path):
    """(sessions, source, values) recorded for a table.

    Sessions are (end timestamp, duration in seconds, exit status) tuples.
    """
    folder = ""
    if memory_dir:
        folder = os.path.join(memory_dir, table_memory_key(table_path))

    sessions = []
    games = os.path.join(folder, "games.tsv") if folder else ""
    if games and os.path.isfile(games):
        try:
            with open(games, "r", encoding="utf-8", errors="replace") as handle:
                for line in handle:
                    parts = line.rstrip("\n").split("\t")
                    if len(parts) < 2:
                        continue
                    try:
                        sessions.append((int(parts[0]), int(parts[1]), parts[2] if len(parts) > 2 else "0"))
                    except ValueError:
                        continue
        except OSError:
            sessions = []

    source, values = read_reg_values(table_path, folder)
    return sessions, source, values


def format_memory_report(table_path, sessions, source, values):
    lines = [os.path.basename(table_path), table_path, ""]
    if sessions:
        total = sum(session[1] for session in sessions)
        lines.append("Parties enregistrées : %d" % len(sessions))
        lines.append("Dernière partie : %s" % format_time(sessions[-1][0]))
        lines.append(
            "Temps de jeu total : %s (moyenne %s)"
            % (format_duration(total), format_duration(total // len(sessions)))
        )
        lines.append("")
        lines.append("Dernières parties :")
        for end, duration, status in sessions[-8:][::-1]:
            suffix = "" if status == "0" else "  (sortie %s)" % status
            lines.append("  %s — %s%s" % (format_time(end), format_duration(duration), suffix))
    else:
        lines.append("Aucune partie enregistrée pour cette table.")

    lines.append("")
    best = top_scores(values) if values else []
    if best:
        lines.append("Meilleurs scores :")
        for rank, (score, name) in enumerate(best, 1):
            lines.append("  %d. %s — %s" % (rank, format_score(score), name or "—"))
        lines.append("")

    if values:
        lines.append("Valeurs enregistrées par la table (%s) :" % source)
        for key, value in values[:24]:
            lines.append("  %s = %s" % (key, value))
        if len(values) > 24:
            lines.append("  … et %d autre(s)" % (len(values) - 24))
    else:
        if source:
            lines.append("Aucune valeur enregistrée pour cette table dans %s :" % source)
            lines.append("la table n'utilise pas SaveValue ou n'a pas encore été jouée.")
        else:
            lines.append("Aucune valeur enregistrée (crédits, scores) :")
            lines.append("la table n'utilise pas SaveValue ou n'a pas encore été jouée.")
    return "\n".join(lines)


def run_dialog(
    rows_path,
    title,
    text,
    favorites_path,
    folders_path,
    hidden_path="",
    memory_dir="",
    help_dialog="",
    help_file="",
    sort_path="",
):
    try:
        import gi

        gi.require_version("Gtk", "3.0")
        gi.require_version("Gdk", "3.0")
        from gi.repository import Gdk, GLib, Gtk
    except (ImportError, ValueError) as exc:  # GTK not available
        print("picker: %s" % exc, file=sys.stderr)
        return 3

    hidden = {os.path.abspath(p) for p in load_lines(hidden_path)}
    loaded = load_rows(rows_path)
    saved_sort = load_lines(sort_path)
    sort_mode = saved_sort[0].strip() if saved_sort else DEFAULT_SORT
    if sort_mode not in {sort_id for sort_id, _label in SORT_MODES}:
        sort_mode = DEFAULT_SORT
    state = {
        "rows": [row for row in loaded if os.path.abspath(row[1]) not in hidden],
        "favorites": {os.path.abspath(p) for p in load_lines(favorites_path)},
        "hidden": hidden,
        "hidden_count": sum(1 for row in loaded if os.path.abspath(row[1]) in hidden),
        "duplicates": [],
        "reported_duplicates": set(),
        "query": "",
        "only_favorites": False,
        "sort": sort_mode,
        "mtime": {},
        "stats": {},
        "scores": {},
        "exit_code": 0,
    }
    known_paths = {os.path.abspath(row[1]) for row in state["rows"]}

    dialog = Gtk.Dialog(title=title)
    dialog.set_default_size(800, 520)
    dialog.set_position(Gtk.WindowPosition.CENTER)

    dialog.add_button("Aide", RESPONSE_HELP)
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

    info_button = Gtk.Button(label="Infos")
    info_button.set_tooltip_text(
        "Parties jouées, crédits et scores enregistrés par la table sélectionnée"
    )
    header.pack_start(info_button, False, False, 0)

    header.pack_start(Gtk.Label(label="Tri"), False, False, 0)
    sort_combo = Gtk.ComboBoxText()
    for sort_id, sort_label in SORT_MODES:
        sort_combo.append(sort_id, sort_label)
    sort_combo.set_tooltip_text(
        "Ordre de la liste — les tables favorites restent en tête, "
        "l'année du flipper est lue entre parenthèses dans le nom"
    )
    header.pack_start(sort_combo, False, False, 0)
    area.pack_start(header, False, False, 0)

    # star, display, path, normalized display, favorite, star markup, highscore, player
    store = Gtk.ListStore(str, str, str, str, bool, str, str, str)
    filtered = store.filter_new()

    def is_visible(row):
        if state["only_favorites"] and not row[4]:
            return False
        needle = state["query"]
        return not needle or needle in row[3]

    def row_visible(model, it, _data):
        return is_visible(model[it])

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

    # Best score the table saved through SaveValue, and the name stored with it
    score_renderer = Gtk.CellRendererText()
    score_renderer.set_property("xalign", 1.0)
    score_column = Gtk.TreeViewColumn("Highscore", score_renderer, text=6)
    score_column.set_min_width(96)
    score_column.set_alignment(0.5)
    score_header = Gtk.Label(label="Highscore")
    score_header.set_tooltip_text("Meilleur score enregistré par la table (SaveValue)")
    score_column.set_widget(score_header)
    score_header.show()
    tree.append_column(score_column)

    player_renderer = Gtk.CellRendererText()
    player_column = Gtk.TreeViewColumn("Joueur", player_renderer, text=7)
    player_column.set_min_width(84)
    player_header = Gtk.Label(label="Joueur")
    player_header.set_tooltip_text("Nom enregistré à côté du score par la table")
    player_column.set_widget(player_header)
    player_header.show()
    tree.append_column(player_column)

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
        # Counted on the store: the filter model is only updated on the next
        # main loop iteration, so it would report 0 right after a rebuild.
        visible = sum(1 for row in store if is_visible(row))
        total = store.iter_n_children(None)
        favs = sum(1 for row in state["rows"] if os.path.abspath(row[1]) in state["favorites"])
        hidden_count = state["hidden_count"]
        message = "%d table(s) affichée(s) sur %d — %d favori(s)" % (visible, total, favs)
        if hidden_count:
            message += " — %d retirée(s)" % hidden_count
        duplicates = len(state["duplicates"])
        if duplicates:
            message += " — %d doublon(s) possible(s)" % duplicates
        status_text.set_text(message)

    def table_mtime(table_path):
        if table_path not in state["mtime"]:
            try:
                state["mtime"][table_path] = os.path.getmtime(table_path)
            except OSError:
                state["mtime"][table_path] = 0.0
        return state["mtime"][table_path]

    def table_stats(table_path):
        if table_path not in state["stats"]:
            state["stats"][table_path] = memory_stats(memory_dir, table_path)
        return state["stats"][table_path]

    def table_score(table_path):
        """(highscore, player) saved by the table, read once per row."""
        if table_path not in state["scores"]:
            folder = os.path.join(memory_dir, table_memory_key(table_path)) if memory_dir else ""
            _source, values = read_reg_values(table_path, folder)
            state["scores"][table_path] = saved_score(values)
        return state["scores"][table_path]

    def sort_key(row):
        mode = state["sort"]
        table_path = row[1]
        if mode in ("date-desc", "date-asc"):
            return (table_mtime(table_path),)
        if mode == "played":
            return (table_stats(table_path)[1],)
        if mode == "games":
            return (table_stats(table_path)[0],)
        if mode in ("year-asc", "year-desc"):
            year = table_year(row[0])
            # Tables without a year in their name stay at the end of the list
            if year == 0:
                return (1, 0)
            return (0, year if mode == "year-asc" else -year)
        return (normalize(row[0]),)

    def ordered_rows():
        """Current order: favorites first, then the chosen sort."""
        rows = state["rows"]
        favorites = [row for row in rows if os.path.abspath(row[1]) in state["favorites"]]
        others = [row for row in rows if os.path.abspath(row[1]) not in state["favorites"]]
        if state["sort"] == DEFAULT_SORT:
            return favorites + others
        reverse = state["sort"] in SORT_REVERSED
        for group in (favorites, others):
            # Alphabetical first so ties keep a predictable order, then the
            # chosen key (Python's sort is stable).
            group.sort(key=lambda row: normalize(row[0]))
            group.sort(key=sort_key, reverse=reverse)
        return favorites + others

    def rebuild():
        """Favorites first, then the current sort, with the list rebuilt."""
        state["duplicates"] = duplicate_groups(state["rows"])
        store.clear()
        ordered = ordered_rows()
        counters = {}
        for display, _path in state["rows"]:
            counters[display] = counters.get(display, 0) + 1
        for display, table_path in ordered:
            # Two tables with the same name: show which folder each one is in.
            label = display
            if counters.get(display, 0) > 1:
                label = "%s — %s" % (display, os.path.basename(os.path.dirname(table_path)))
            is_fav = os.path.abspath(table_path) in state["favorites"]
            score, player = table_score(table_path)
            store.append([
                STAR_ON if is_fav else STAR_OFF,
                label,
                table_path,
                normalize(label),
                is_fav,
                STAR_MARKUP % (STAR_ON if is_fav else STAR_OFF),
                format_score(score),
                player or "—",
            ])
        filtered.refilter()
        refresh_status()

    def on_sort_changed(combo):
        mode = combo.get_active_id() or DEFAULT_SORT
        if mode == state["sort"]:
            return
        state["sort"] = mode
        if sort_path:
            save_lines(sort_path, [mode])
        rebuild()
        select_first_visible()

    sort_combo.set_active_id(state["sort"])
    sort_combo.connect("changed", on_sort_changed)

    def warn_duplicates(groups):
        """List the tables that look like copies of each other."""
        lines = []
        for group in groups[:12]:
            lines.append("%s  (%s)" % (os.path.basename(group[0]), describe_size(group[0])))
            for table_path in group:
                lines.append("    " + table_path)
        if len(groups) > 12:
            lines.append("… et %d autre(s)" % (len(groups) - 12))
        lines.append("")
        lines.append("Une seule copie suffit : retirez les autres avec « Retirer ».")
        warning = Gtk.MessageDialog(
            transient_for=dialog,
            modal=True,
            message_type=Gtk.MessageType.WARNING,
            buttons=Gtk.ButtonsType.CLOSE,
            text="%d doublon(s) possible(s) : même nom et même taille" % len(groups),
        )
        warning.format_secondary_text("\n".join(lines))
        warning.run()
        warning.destroy()

    def check_duplicates(announce):
        """Look for copies in the list, at start-up and after each addition.

        The count always lands in the status bar; the warning window is shown
        once per set of groups, so it does not come back on every rebuild.
        """
        groups = duplicate_groups(state["rows"])
        state["duplicates"] = groups
        if not announce or not groups:
            return
        signature = tuple(tuple(group) for group in groups)
        if signature in state["reported_duplicates"]:
            return
        state["reported_duplicates"].add(signature)
        warn_duplicates(groups)

    def show_infos():
        """Sessions and saved values of the selected table."""
        table_path = selected_path()
        if not table_path:
            refresh_status("Sélectionnez une table pour afficher ses infos")
            return
        sessions, source, values = read_memory(memory_dir, table_path)
        text = format_memory_report(table_path, sessions, source, values)

        window = Gtk.Dialog(
            title="Infos — %s" % os.path.basename(table_path), transient_for=dialog, modal=True
        )
        window.set_default_size(640, 480)
        window.add_button("Fermer", Gtk.ResponseType.CLOSE)
        content = window.get_content_area()
        content.set_border_width(8)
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
        content.pack_start(scroller, True, True, 0)
        window.show_all()
        window.run()
        window.destroy()

    info_button.connect("clicked", lambda _button: show_infos())

    def show_help_text():
        """Plain help window, used when the help script cannot run."""
        help_content = ""
        if help_file and os.path.isfile(help_file):
            with open(help_file, "r", encoding="utf-8", errors="replace") as handle:
                help_content = handle.read()
        if not help_content:
            help_content = "Aide indisponible : fichier d'aide introuvable."

        window = Gtk.Dialog(title="Aide", transient_for=dialog, modal=True)
        window.set_default_size(640, 520)
        window.add_button("Fermer", Gtk.ResponseType.CLOSE)
        content = window.get_content_area()
        content.set_border_width(8)
        view = Gtk.TextView()
        view.set_editable(False)
        view.set_cursor_visible(False)
        view.set_monospace(True)
        view.set_wrap_mode(Gtk.WrapMode.WORD)
        view.set_left_margin(8)
        view.set_right_margin(8)
        view.set_top_margin(6)
        view.set_bottom_margin(6)
        view.get_buffer().set_text(help_content)
        scroller = Gtk.ScrolledWindow()
        scroller.set_policy(Gtk.PolicyType.AUTOMATIC, Gtk.PolicyType.AUTOMATIC)
        scroller.add(view)
        content.pack_start(scroller, True, True, 0)
        window.show_all()
        window.run()
        window.destroy()

    def show_help():
        """Back to the help window. Returns \"editor\", \"quit\" or \"\"."""
        if help_dialog and os.path.isfile(help_dialog) and help_file and os.path.isfile(help_file):
            command = [sys.executable or "python3", help_dialog, "--file", help_file]
            try:
                code = subprocess.call(
                    command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
                )
            except OSError:
                code = 3
            if code == 10:
                return "editor"
            if code == 0:
                return ""
            if code == 1:
                return "quit"
            # 2/3: no usable dialog there, show the text in this window instead.
        show_help_text()
        return ""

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
        skipped = []
        for display, table_path in found:
            key = os.path.abspath(table_path)
            if key in known_paths:
                skipped.append(display)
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
        # A table that just joined the list may be a copy of one already there
        check_duplicates(announce=True)
        message = "%d table(s) dans %s — %d ajoutée(s)" % (len(found), os.path.basename(root), added)
        if skipped:
            names = ", ".join(skipped[:3])
            if len(skipped) > 3:
                names += "…"
            message = "Déjà dans la liste : %d (%s) — %s" % (len(skipped), names, message)
        refresh_status(message)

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
        elif response == RESPONSE_HELP:
            widget.stop_emission_by_name("response")
            action = show_help()
            if action:
                state["exit_code"] = EXIT_EDITOR if action == "editor" else 1
                widget.destroy()

    dialog.connect("response", on_response)

    dialog.show_all()
    rebuild()
    select_first_visible()

    # Duplicates are checked when the list opens, without asking the user
    def startup_check():
        check_duplicates(announce=True)
        return False

    GLib.timeout_add(300, startup_check)

    response = dialog.run()
    chosen = selected_path() if response in (Gtk.ResponseType.OK, Gtk.ResponseType.ACCEPT) else ""
    dialog.destroy()

    if state["exit_code"]:
        return state["exit_code"]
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
    parser.add_argument("--memory", help="table memory folder (games + saved values)")
    parser.add_argument("--help-dialog", help="help window script (vpinball-help.py)")
    parser.add_argument("--help-file", help="help text shown by the Aide button")
    parser.add_argument("--sort", help="remembered list order (one sort id)")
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
        args.rows,
        args.title,
        args.text,
        args.favorites,
        args.folders,
        args.hidden,
        args.memory,
        args.help_dialog,
        args.help_file,
        args.sort,
    )


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
