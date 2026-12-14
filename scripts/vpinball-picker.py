#!/usr/bin/env python3
# license:GPLv3+
"""Table picker for vpinball-play.

A small GTK3 dialog: a search field next to the "Tables" label, a favorites
filter and a type filter (Visual Pinball / Future Pinball), the list of known
tables (favorites first, star column to toggle, a "Type" column marking the
Future Pinball ones), and the buttons Quitter / Dossier… / Favori / Doublons /
Retirer / Autres fichiers / Jouer.

Used by scripts/vpinball-play.sh when PyGObject is available; yad and zenity
remain as fallbacks (without favorites/folder import).

Rows file: one "display<TAB>path" line per table. Output: the selected path,
"OTHER" when the "Autres fichiers" button is pressed, nothing on cancel.

Favorites : one absolute path per line (~/.local/share/VPinballX/favorite-tables.txt)
Folders   : one absolute folder per line; every table inside is listed.
Hidden    : one absolute path per line; those tables are kept out of the list
            (~/.local/share/VPinballX/hidden-tables.txt). The "Retirer" button
            (or Delete) asks what to do: "Retirer de la liste" hides the table
            (opening it again through "Autres fichiers" makes it come back),
            "Supprimer du disque" deletes the file itself, after a second
            confirmation.

Duplicates: tables sharing a file name and a size under different paths are
            checked automatically — at start-up and after each addition — and
            the status bar counts them. When new ones appear, a warning lists
            the groups with their full paths; the "Doublons" button shows them
            again on demand.

Memory    : "$VPINBALL_TABLE_MEMORY"/<md5 of the path> holds games.tsv (one
            line per played game), a copy of the values the table saved
            through SaveValue (user/VPReg.ini: credits, high scores, …) and
            the F12 information the engine wrote for the table
            (tableinfo.json), re-read only when the table file changes.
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
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import unicodedata

STAR_ON = "★"
STAR_OFF = "☆"
# Stars are drawn through Pango markup so the column can be larger than the
# table labels without changing the stored values.
STAR_MARKUP = '<span size="xx-large">%s</span>'
TABLE_SUFFIXES = (".vpx", ".vpz", ".vpt", ".fpt")
# Future Pinball tables are played by Future Pinball itself (under Wine);
# the Visual Pinball engine cannot read them.
FUTURE_PINBALL_SUFFIX = ".fpt"
MAX_SCAN_DEPTH = 3

RESPONSE_FOLDER = 3
RESPONSE_FAVORITE = 4
RESPONSE_REMOVE = 5
RESPONSE_HELP = 6
# Answers of the "Retirer" question: keep the table out of the list, or delete
# the file from the disk.
RESPONSE_HIDE = 7
RESPONSE_DELETE = 8
RESPONSE_DUPLICATES = 9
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
    ("score-asc", "Highscore ↑"),
    ("score-desc", "Highscore ↓"),
    ("player-asc", "Joueur A→Z"),
    ("player-desc", "Joueur Z→A"),
]
DEFAULT_SORT = "default"
# Newest / most played first for these ones. The score, player and year orders
# carry their direction in their key, so tables without a value stay last in
# both directions.
SORT_REVERSED = {"name-desc", "date-desc", "played", "games"}

# Type of a table, shown in the "Type" column and offered by the filter above
# the list: Future Pinball tables are played by Future Pinball itself (under
# Wine), the Visual Pinball engine cannot read them.
KIND_FILTERS = [
    ("all", "Toutes"),
    ("vp", "Visual Pinball"),
    ("fp", "Future Pinball"),
]
KIND_MARKUP = {
    "vp": '<span size="small" foreground="#8b8b99">VPX</span>',
    "fp": '<span size="small" weight="bold" foreground="#e0a020">FP</span>',
}


# ---------------------------------------------------------------- utilities


def normalize(text):
    """Lowercase and drop accents so "Bumper" matches "Búmper"."""
    decomposed = unicodedata.normalize("NFKD", text)
    return "".join(c for c in decomposed if not unicodedata.combining(c)).lower()


class Descending:
    """Sort key that reverses text order, to keep missing values last."""

    __slots__ = ("value",)

    def __init__(self, value):
        self.value = value

    def __eq__(self, other):
        return isinstance(other, Descending) and self.value == other.value

    def __lt__(self, other):
        return other.value < self.value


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


def delete_table_files(table_path):
    """Delete a table file from the disk.

    Returns (deleted paths, error). Only the table itself is removed: the
    backglass, the PUP pack and the saved values keep their own files, and the
    empty folder of a nested .vpz pack is dropped once nothing is left in it.
    """
    deleted = []
    try:
        os.remove(table_path)
        deleted.append(table_path)
    except OSError as exc:
        return deleted, str(exc)

    parent = os.path.dirname(table_path)
    if os.path.basename(parent).lower().endswith(".vpz") and os.path.isdir(parent):
        try:
            if not os.listdir(parent):
                os.rmdir(parent)
                deleted.append(parent)
        except OSError:
            pass
    return deleted, ""


def duplicate_groups(rows):
    """Groups of rows sharing a file name and a size under different paths.

    Two copies of the same table usually keep the name and the size, so this
    catches the common case without hashing every file. The same path listed
    twice is not a duplicate: the list already deduplicates those.
    """
    # Same name first: a table whose name is unique in the list cannot have a
    # copy in it, so its size never has to be read (one stat per table cost
    # several seconds on a slow mount).
    by_name = {}
    for _display, table_path in rows:
        by_name.setdefault(os.path.basename(table_path).lower(), []).append(table_path)

    groups = []
    for paths in by_name.values():
        if len(paths) < 2:
            continue
        buckets = {}
        for table_path in paths:
            try:
                size = os.path.getsize(table_path)
            except OSError:
                continue
            buckets.setdefault(size, set()).add(os.path.abspath(table_path))
        for unique in buckets.values():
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


_KEY_CACHE = {}
_KEY_CACHE_FILE = ""
_KEY_CACHE_DIRTY = False
_NO_INI = set()


def load_memory_keys(memory_dir):
    """Path → memory folder name, read from the cache kept next to the journals.

    The name is the md5 of the resolved path, and os.path.realpath() on every
    table costs several seconds on a slow mount while the answer never changes
    for a given path. Tables already known to have no user/VPReg.ini are kept
    in the same file, so their folder is not visited again.
    """
    global _KEY_CACHE_FILE
    _KEY_CACHE.clear()
    _NO_INI.clear()
    _KEY_CACHE_FILE = os.path.join(memory_dir, "table-keys.tsv") if memory_dir else ""
    if not _KEY_CACHE_FILE:
        return
    try:
        with open(_KEY_CACHE_FILE, "r", encoding="utf-8", errors="replace") as handle:
            for line in handle:
                parts = line.rstrip("\n").split("\t")
                if len(parts) < 2 or not parts[0] or not parts[1]:
                    continue
                _KEY_CACHE[parts[0]] = parts[1]
                if len(parts) > 2 and parts[2] == "none":
                    _NO_INI.add(parts[0])
    except OSError:
        pass


def save_memory_keys():
    """Remember the keys computed during this run (silently ignored on error)."""
    if not _KEY_CACHE_FILE or not _KEY_CACHE_DIRTY:
        return
    tmp = _KEY_CACHE_FILE + ".tmp"
    try:
        os.makedirs(os.path.dirname(_KEY_CACHE_FILE), exist_ok=True)
        with open(tmp, "w", encoding="utf-8") as handle:
            for path in sorted(_KEY_CACHE):
                state = "\tnone" if path in _NO_INI else ""
                handle.write("%s\t%s%s\n" % (path, _KEY_CACHE[path], state))
        os.replace(tmp, _KEY_CACHE_FILE)
    except OSError:
        pass


def table_memory_key(path):
    """Folder name used by the shell: md5 of the resolved table path."""
    global _KEY_CACHE_DIRTY
    key = _KEY_CACHE.get(path)
    if key is None:
        key = hashlib.md5(os.path.realpath(path).encode("utf-8")).hexdigest()
        if _KEY_CACHE_FILE:
            _KEY_CACHE[path] = key
            _KEY_CACHE_DIRTY = True
    return key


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


def read_reg_file(path):
    """Sections of a VPReg.ini: {section: [(key, value)]}."""
    sections = {}
    current = ""
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as handle:
            for line in handle:
                line = line.rstrip("\n")
                if line.startswith("[") and line.endswith("]"):
                    current = line[1:-1].strip()
                    sections.setdefault(current, [])
                elif "=" in line and current:
                    key, _, value = line.partition("=")
                    sections[current].append((key.strip(), value.strip()))
    except OSError:
        return {}
    return sections


def reg_values_for(sections, table_path, source):
    """(label, values) of the section that belongs to the table."""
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
    return reg_values_for(read_reg_file(source), table_path, source)


def table_score_values(table_path, memory_folder):
    """Saved values for the score column, read from the local copy first.

    The launcher refreshes table-memory/<key>/VPReg.ini after each game, so
    reading it avoids one stat and one open per table in the library folders
    (several seconds when they live on a slow mount). A table played outside
    the launcher has no copy yet: its file is read once here and copied, so
    the next opening stays local. Tables with nothing saved are remembered,
    so their folder is not visited again.
    """
    backup = os.path.join(memory_folder, "VPReg.ini") if memory_folder else ""
    if backup and os.path.isfile(backup):
        return reg_values_for(read_reg_file(backup), table_path, backup)
    if table_path in _NO_INI:
        return "", []

    live = os.path.join(os.path.dirname(table_path), "user", "VPReg.ini")
    if not os.path.isfile(live):
        remember_no_scores(table_path)
        return "", []
    values = reg_values_for(read_reg_file(live), table_path, live)
    if not values[1]:
        # The file is there but holds nothing for this table: the next
        # openings do not need to visit the folder again.
        remember_no_scores(table_path)
        return values
    if memory_folder:
        try:
            os.makedirs(memory_folder, exist_ok=True)
            shutil.copyfile(live, backup)
        except (OSError, shutil.Error):
            pass
    return values


def remember_no_scores(table_path):
    """Note that nothing is saved for the table, and keep the key cache dirty.

    The launcher refreshes the local copy after each game, and that copy is
    looked at first: the note only saves the visits to the table folder.
    """
    global _KEY_CACHE_DIRTY
    if table_path in _NO_INI:
        return
    _NO_INI.add(table_path)
    if _KEY_CACHE_FILE:
        _KEY_CACHE.setdefault(table_path, table_memory_key(table_path))
        _KEY_CACHE_DIRTY = True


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


def is_future_pinball_table(table_path):
    return os.path.splitext(table_path)[1].lower() == FUTURE_PINBALL_SUFFIX


def read_table_info(engine, table_path):
    """Information the engine writes for a table with '-TableInfo'.

    Returns (info, error): info is the parsed JSON or None, error says why the
    information is missing. The engine loads the table without a renderer.
    """
    if not engine or not os.path.isfile(engine):
        return None, "moteur introuvable"
    try:
        completed = subprocess.run(
            [engine, "-TableInfo", table_path],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            timeout=180,
            check=False,
        )
    except (OSError, subprocess.SubprocessError) as exc:
        return None, "lecture impossible (%s)" % exc
    output = completed.stdout.decode("utf-8", "replace")
    if completed.returncode != 0:
        return None, "le moteur n'a pas pu lire la table (code %d)" % completed.returncode
    # The engine logs to the standard output too: the JSON starts on the line
    # holding a lone "{", which no log line produces.
    lines = output.splitlines()
    for index, line in enumerate(lines):
        if line.strip() == "{":
            try:
                # The log keeps writing after the JSON: only decode the object.
                info, _end = json.JSONDecoder().raw_decode("\n".join(lines[index:]))
                return info, ""
            except ValueError:
                return None, "réponse du moteur illisible"
    return None, "le moteur n'a rien renvoyé pour cette table"


def table_info_stamp(table_path):
    """Size and modification time of the table file, as one comparable string."""
    try:
        stat = os.stat(table_path)
    except OSError:
        return ""
    return "%d\t%d" % (stat.st_size, stat.st_mtime_ns)


def cached_table_info(memory_dir, table_path):
    """The engine answer kept for this table, when the file did not change.

    '-TableInfo' loads the whole table (images, sounds, primitives): a second
    on a small one, a dozen seconds on a heavy one. The answer only changes
    with the file, so it is kept next to the play history and shown at once
    while nothing has to be read again.
    """
    if not memory_dir:
        return None
    folder = os.path.join(memory_dir, table_memory_key(table_path))
    try:
        with open(os.path.join(folder, "tableinfo.stamp"), "r", encoding="utf-8") as handle:
            stamp = handle.read().strip()
        if stamp != table_info_stamp(table_path):
            return None
        with open(os.path.join(folder, "tableinfo.json"), "r", encoding="utf-8") as handle:
            info = json.load(handle)
    except (OSError, ValueError):
        return None
    return info if isinstance(info, dict) else None


def remember_table_info(memory_dir, table_path, info):
    """Keep an engine answer for the next openings of the Infos window."""
    if not memory_dir or not isinstance(info, dict):
        return
    folder = os.path.join(memory_dir, table_memory_key(table_path))
    json_path = os.path.join(folder, "tableinfo.json")
    try:
        os.makedirs(folder, exist_ok=True)
        with open(json_path + ".tmp", "w", encoding="utf-8") as handle:
            json.dump(info, handle, ensure_ascii=False)
        os.replace(json_path + ".tmp", json_path)
        with open(os.path.join(folder, "tableinfo.stamp"), "w", encoding="utf-8") as handle:
            handle.write(table_info_stamp(table_path) + "\n")
    except OSError:
        pass


# Names of the paths the engine reports, in its own order.
PATH_LABELS = {
    "table": "Table",
    "folder": "Dossier de la table",
    "tableIni": "Réglages de la table (.ini)",
    "userIni": "Scores et valeurs (user/VPReg.ini)",
    "backglass": "Backglass (.directb2s)",
    "pupvideos": "Pack PinUP (pupvideos)",
    "report": "Rapport de l'assistant (.md)",
}


def future_pinball_paths(table_path):
    """Paths related to a Future Pinball table, laid out like the engine ones."""
    folder = os.path.dirname(table_path)
    stem = os.path.splitext(os.path.basename(table_path))[0]
    entries = [{"what": "table", "path": table_path, "exists": True},
               {"what": "folder", "path": folder, "exists": True}]
    for name in (stem + ".fpl", "screenshot.jpg", "screenshot.png", "default.cfg"):
        candidate = os.path.join(folder, name)
        if os.path.isfile(candidate):
            entries.append({"what": name, "path": candidate, "exists": True})
    return entries


def format_paths_section(entries):
    lines = ["Chemins"]
    for entry in entries or []:
        path = entry.get("path") or ""
        if not path:
            continue
        label = PATH_LABELS.get(entry.get("what"), entry.get("what") or "")
        lines.append("  %s : %s%s" % (label, path, "" if entry.get("exists") else "  (absent)"))
    if len(lines) == 1:
        lines.append("  Aucun chemin connu pour cette table.")
    return lines


def format_table_info(info, table_path, error=""):
    """Sections "Table (F12)" and "Chemins" of the Infos window."""
    lines = ["Table (F12)"]
    if info is None:
        lines.append("  Informations indisponibles : %s." % (error or "moteur introuvable"))
        lines.append("")
        lines.extend(format_paths_section(None))
        return lines

    def add(label, value):
        text = (value or "").strip().replace("\r\n", "\n").replace("\r", "\n")
        if text:
            lines.append("  %s : %s" % (label, text.replace("\n", "\n      ")))

    add("Nom", info.get("name"))
    add("Auteur", info.get("author"))
    add("Version", info.get("version"))
    add("Date de sortie", info.get("releaseDate"))
    add("Email", info.get("email"))
    add("Site", info.get("website"))
    add("Blurb", info.get("blurb"))
    add("Description", info.get("description"))
    add("Règles", info.get("rules"))
    saved = (info.get("dateSaved") or "").strip()
    if saved:
        lines.append("  Enregistrée : %s (révision %s)" % (saved, info.get("revision", 0)))
    add("Capture", info.get("screenshot"))
    counts = info.get("counts") or {}
    if counts:
        lines.append(
            "  Éléments : %d parts, %d images, %d sons, %d polices, %d collections"
            % (
                counts.get("parts", 0),
                counts.get("images", 0),
                counts.get("sounds", 0),
                counts.get("fonts", 0),
                counts.get("collections", 0),
            )
        )
    if info.get("scriptLines"):
        lines.append("  Script : %d lignes" % info["scriptLines"])
    custom = info.get("customInfo") or []
    if custom:
        lines.append("  Infos personnalisées :")
        for entry in custom:
            lines.append("    %s = %s" % (entry.get("tag", ""), entry.get("value", "")))
    lines.append("")
    lines.extend(format_paths_section(info.get("paths")))
    return lines


def format_table_info_pending(table_path):
    """First section of the Infos window while the engine reads the table."""
    lines = [
        "Table (F12)",
        "  Lecture de la table par le moteur…",
        "  (le moteur charge la table entière : quelques secondes sur une grosse table)",
        "",
    ]
    lines.extend(format_paths_section(None))
    return lines


def format_future_pinball_info(table_path):
    """Future Pinball tables keep their metadata in the .fpt: only list the paths."""
    lines = [
        "Table Future Pinball",
        "  Jouée par Future Pinball sous Wine ; les informations F12 sont celles",
        "  de Visual Pinball et n'existent pas pour ce format.",
        "",
    ]
    lines.extend(format_paths_section(future_pinball_paths(table_path)))
    return lines


def format_memory_report(table_path, sessions, source, values, extra_lines=None):
    lines = [os.path.basename(table_path), table_path, ""]
    if extra_lines:
        lines.extend(extra_lines)
        lines.append("")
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
    engine="",
    hold_path="",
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
    # Memory folder names, cached: resolving every table path at each opening
    # is what made the list slow to come back after a game.
    load_memory_keys(memory_dir)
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
        "kind": "all",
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
    duplicates_button = dialog.add_button("Doublons", RESPONSE_DUPLICATES)
    duplicates_button.set_tooltip_text(
        "Rechercher les tables qui ont le même nom et la même taille"
    )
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

    kind_filter = Gtk.ComboBoxText()
    for kind_id, kind_label in KIND_FILTERS:
        kind_filter.append(kind_id, kind_label)
    kind_filter.set_active_id("all")
    kind_filter.set_tooltip_text(
        "N'afficher que les tables Visual Pinball, que les tables Future Pinball, ou toutes"
    )
    header.pack_start(kind_filter, False, False, 0)

    info_button = Gtk.Button(label="Infos")
    info_button.set_tooltip_text(
        "Informations F12 et chemins de la table, parties jouées, crédits et scores"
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

    # star, display, path, normalized display, favorite, star markup, highscore,
    # player, kind, kind markup
    store = Gtk.ListStore(str, str, str, str, bool, str, str, str, str, str)
    filtered = store.filter_new()

    def is_visible(row):
        if state["only_favorites"] and not row[4]:
            return False
        if state["kind"] != "all" and row[8] != state["kind"]:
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

    # Mark of the table type: a Future Pinball table is not read by the engine,
    # so it is flagged in the list like the favorites are starred.
    kind_renderer = Gtk.CellRendererText()
    kind_renderer.set_property("xalign", 0.5)
    kind_column = Gtk.TreeViewColumn("Type", kind_renderer, markup=9)
    kind_column.set_min_width(48)
    kind_header = Gtk.Label(label="Type")
    kind_header.set_xalign(0.5)
    kind_header.set_tooltip_text(
        "FP : table Future Pinball (jouée par Future Pinball sous Wine) — "
        "VPX : table Visual Pinball"
    )
    kind_column.set_widget(kind_header)
    kind_header.show()
    tree.append_column(kind_column)

    renderer = Gtk.CellRendererText()
    column = Gtk.TreeViewColumn("Table", renderer, text=1)
    column.set_expand(True)
    table_header = Gtk.Label(label="Table")
    table_header.set_tooltip_text("Nom de la table")
    column.set_widget(table_header)
    table_header.show()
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

    # A click on a header orders the list by that column: ascending, then
    # descending, then back to the order the launcher handed us.
    header_targets = [
        (column, table_header, "Table", "name", "name-desc"),
        (score_column, score_header, "Highscore", "score-asc", "score-desc"),
        (player_column, player_header, "Joueur", "player-asc", "player-desc"),
    ]
    for header_column, header_label, header_text, _up, _down in header_targets:
        header_column.set_clickable(True)
        header_label.set_tooltip_text(
            "%s — clic : croissant, décroissant, puis ordre par défaut" % header_label.get_text()
        )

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
            state["scores"][table_path] = saved_score(table_score_values(table_path, folder)[1])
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
        if mode in ("score-asc", "score-desc"):
            score = table_score(table_path)[0]
            # Tables that saved no score stay at the end of the list
            if score is None:
                return (1, 0)
            return (0, score if mode == "score-asc" else -score)
        if mode in ("player-asc", "player-desc"):
            player = table_score(table_path)[1]
            # Tables without a player name stay at the end of the list
            if not player:
                return (1, Descending(""))
            player_key = normalize(player)
            return (0, player_key if mode == "player-asc" else Descending(player_key))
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
            kind = "fp" if is_future_pinball_table(table_path) else "vp"
            store.append([
                STAR_ON if is_fav else STAR_OFF,
                label,
                table_path,
                normalize(label),
                is_fav,
                STAR_MARKUP % (STAR_ON if is_fav else STAR_OFF),
                format_score(score),
                player or "—",
                kind,
                KIND_MARKUP[kind],
            ])
        filtered.refilter()
        refresh_status()

    def update_headers():
        """Arrow in the header of the column that orders the list."""
        for _column, header_label, header_text, up, down in header_targets:
            mode = state["sort"]
            arrow = " ↑" if mode == up else (" ↓" if mode == down else "")
            header_label.set_text(header_text + arrow)

    def set_sort(mode):
        if mode not in {sort_id for sort_id, _label in SORT_MODES}:
            mode = DEFAULT_SORT
        state["sort"] = mode
        if sort_path:
            save_lines(sort_path, [mode])
        # Same order in the « Tri » menu; its handler sees the state is already
        # set and stops there, so nothing is rebuilt twice.
        sort_combo.set_active_id(mode)
        update_headers()
        rebuild()
        select_first_visible()

    def set_sort_from_header(up, down):
        """Click on a column header: ascending, descending, then default."""
        if state["sort"] == up:
            set_sort(down)
        elif state["sort"] == down:
            set_sort(DEFAULT_SORT)
        else:
            set_sort(up)

    def on_sort_changed(combo):
        mode = combo.get_active_id() or DEFAULT_SORT
        if mode == state["sort"]:
            return
        set_sort(mode)

    for header_column, _label, _text, up_mode, down_mode in header_targets:
        header_column.connect(
            "clicked", lambda _column, up=up_mode, down=down_mode: set_sort_from_header(up, down)
        )

    sort_combo.set_active_id(state["sort"])
    sort_combo.connect("changed", on_sort_changed)
    update_headers()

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
        """F12 information, paths, sessions and saved values of the selected table.

        The window opens at once with what is local (play history, saved
        values, and the engine answer kept from a previous opening); the
        engine reading, which costs a dozen seconds on a heavy table, runs in
        the background and fills the first section when it lands.
        """
        table_path = selected_path()
        if not table_path:
            refresh_status("Sélectionnez une table pour afficher ses infos")
            return
        sessions, source, values = read_memory(memory_dir, table_path)
        future = is_future_pinball_table(table_path)
        info = None if future else cached_table_info(memory_dir, table_path)
        if future:
            details = format_future_pinball_info(table_path)
        elif info is not None:
            details = format_table_info(info, table_path)
        else:
            details = format_table_info_pending(table_path)
        text = format_memory_report(table_path, sessions, source, values, extra_lines=details)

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

        if not future and info is None:
            # The thread only runs the engine; the window is touched from the
            # GTK thread, in the idle callback, and only while it is alive.
            alive = {"open": True}

            def filled(info, error):
                if alive["open"]:
                    details = format_table_info(info, table_path, error)
                    view.get_buffer().set_text(
                        format_memory_report(table_path, sessions, source, values, extra_lines=details)
                    )
                    refresh_status()
                return False

            def read():
                found, error = read_table_info(engine, table_path)
                if found is not None:
                    remember_table_info(memory_dir, table_path, found)
                GLib.idle_add(filled, found, error)

            window.connect("destroy", lambda _window: alive.update(open=False))
            refresh_status("Lecture de la table par le moteur…")
            threading.Thread(target=read, daemon=True).start()

        window.run()
        window.destroy()
        refresh_status()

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

    def forget_table(table_path, message):
        """Drop a table from the list, the favorites and the hidden file."""
        key = os.path.abspath(table_path)
        state["rows"] = [row for row in state["rows"] if os.path.abspath(row[1]) != key]
        known_paths.discard(key)
        if key in state["favorites"]:
            state["favorites"].discard(key)
            save_lines(favorites_path, state["favorites"])
        if key in state["hidden"]:
            state["hidden"].discard(key)
            save_lines(hidden_path, state["hidden"])
        rebuild()
        select_first_visible()
        refresh_status(message)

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

    def delete_table(table_path):
        """Delete the table file from the disk, after a second confirmation."""
        warning = Gtk.MessageDialog(
            transient_for=dialog,
            modal=True,
            message_type=Gtk.MessageType.WARNING,
            buttons=Gtk.ButtonsType.NONE,
            text="Supprimer définitivement « %s » ?" % os.path.basename(table_path),
        )
        warning.format_secondary_text(
            "Le fichier sera effacé du disque, sans passer par la corbeille :\n\n"
            "%s\n\n"
            "Seule la table est supprimée : la backglass, le pack PUP, les valeurs "
            "enregistrées (user/VPReg.ini) et l'historique des parties restent.\n\n"
            "Cette action est irréversible." % table_path
        )
        warning.add_button("Annuler", Gtk.ResponseType.CANCEL)
        warning.add_button("Supprimer définitivement", Gtk.ResponseType.YES)
        warning.set_default_response(Gtk.ResponseType.CANCEL)
        answer = warning.run()
        warning.destroy()
        if answer != Gtk.ResponseType.YES:
            refresh_status("Suppression annulée — %s" % os.path.basename(table_path))
            return

        deleted, error = delete_table_files(table_path)
        if error:
            failure = Gtk.MessageDialog(
                transient_for=dialog,
                modal=True,
                message_type=Gtk.MessageType.ERROR,
                buttons=Gtk.ButtonsType.CLOSE,
                text="Suppression impossible",
            )
            failure.format_secondary_text("%s\n\n%s" % (table_path, error))
            failure.run()
            failure.destroy()
            refresh_status("Suppression impossible : %s" % os.path.basename(table_path))
            return
        forget_table(table_path, "Supprimée du disque : %s" % os.path.basename(table_path))

    def remove_table(table_path):
        """Ask what "Retirer" means for the selected table, then do it."""
        if not table_path:
            refresh_status("Sélectionnez une table pour la retirer")
            return
        question = Gtk.MessageDialog(
            transient_for=dialog,
            modal=True,
            message_type=Gtk.MessageType.QUESTION,
            buttons=Gtk.ButtonsType.NONE,
            text="Retirer « %s » de la liste ?" % os.path.basename(table_path),
        )
        question.format_secondary_text(
            "%s\n\n"
            "« Retirer de la liste » cache seulement la table : elle revient si vous "
            "l'ouvrez par « Autres fichiers ».\n"
            "« Supprimer du disque » efface le fichier après une seconde confirmation."
            % table_path
        )
        question.add_button("Annuler", Gtk.ResponseType.CANCEL)
        question.add_button("Retirer de la liste", RESPONSE_HIDE)
        question.add_button("Supprimer du disque", RESPONSE_DELETE)
        question.set_default_response(Gtk.ResponseType.CANCEL)
        answer = question.run()
        question.destroy()
        if answer == RESPONSE_HIDE:
            hide_table(table_path)
        elif answer == RESPONSE_DELETE:
            delete_table(table_path)

    def show_duplicates():
        """List the tables that look like copies of each other, on demand."""
        groups = duplicate_groups(state["rows"])
        state["duplicates"] = groups
        refresh_status()
        if groups:
            warn_duplicates(groups)
            return
        info = Gtk.MessageDialog(
            transient_for=dialog,
            modal=True,
            message_type=Gtk.MessageType.INFO,
            buttons=Gtk.ButtonsType.CLOSE,
            text="Aucun doublon détecté",
        )
        info.format_secondary_text(
            "Aucune table de la liste ne partage un nom et une taille avec une autre.\n\n"
            "Les copies sont cherchées à l'ouverture de la liste et après chaque ajout "
            "de dossier ; ce bouton relance la recherche."
        )
        info.run()
        info.destroy()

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

    def on_kind_filter_changed(_combo):
        state["kind"] = kind_filter.get_active_id() or "all"
        filtered.refilter()
        refresh_status()
        select_first_visible()

    kind_filter.connect("changed", on_kind_filter_changed)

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
            remove_table(selected_path())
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
            remove_table(selected_path())
        elif response == RESPONSE_DUPLICATES:
            widget.stop_emission_by_name("response")
            show_duplicates()
        elif response == RESPONSE_HELP:
            widget.stop_emission_by_name("response")
            action = show_help()
            if action:
                state["exit_code"] = EXIT_EDITOR if action == "editor" else 1
                widget.destroy()

    dialog.connect("response", on_response)

    # Duplicates are checked when the list opens, without asking the user
    def startup_check():
        check_duplicates(announce=True)
        return False

    def open_dialog():
        """Show the list and wait for the user (the rows are already built)."""
        dialog.show_all()
        select_first_visible()
        GLib.timeout_add(300, startup_check)

    rebuild()

    # A picker started while a table was loading waits here: its GTK start-up
    # (~1 s) is paid during the game, and the list shows as soon as the
    # launcher writes the file it watches.
    if hold_path:
        def wait_for_launcher():
            if not os.path.isfile(hold_path):
                return True
            try:
                with open(hold_path, "r", encoding="utf-8", errors="replace") as handle:
                    request = handle.read().strip()
            except OSError:
                request = ""
            played = request.partition("\t")[2].strip()
            if played:
                # That game may have saved a score: read this row again.
                state["scores"].pop(played, None)
                state["stats"].pop(played, None)
                rebuild()
            open_dialog()
            return False

        GLib.timeout_add(20, wait_for_launcher)
    else:
        open_dialog()

    response = dialog.run()
    chosen = selected_path() if response in (Gtk.ResponseType.OK, Gtk.ResponseType.ACCEPT) else ""
    dialog.destroy()
    save_memory_keys()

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
    parser.add_argument("--engine", help="vpinball binary the Infos button reads tables with")
    parser.add_argument(
        "--hold",
        help="build the list now, show it when this file appears (written by the launcher "
        "when the table closes): the GTK start-up is paid during the game",
    )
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
        args.engine,
        args.hold,
    )


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
