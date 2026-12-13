# Roadmap — Agent VPX (validation par exécution)

Dernière mise à jour : 2026-12-13
Statut : proposition, Phase 0 à implémenter par Erik

## Principe directeur

Rien n'est « vérifié » tant qu'un run n'a pas produit un résultat comparable à
une référence. L'agent assisté par LLM vient **après** le banc de mesure, jamais
avant. Chaque phase livre un artefact utilisable sans IA : si l'agent disparaît,
le travail reste utile.

Règle de sortie de phase : critère mesurable, exécuté en CI, pas une case cochée.

## Hors périmètre (assumé)

- Fine-tuning d'un modèle sur des paires « problème → patch » : données
  insuffisantes, corpus sous copyright, gain non démontré face à RAG + outils.
- Orchestrateur à cinq sous-agents : la boucle est séquentielle et dominée par
  un vérificateur déterministe. Deux contextes séparés (proposeur / critique)
  suffisent.
- Bot GitHub : après la CLI, et seulement si le bruit est gérable.
- Écriture directe dans un `.vpx` binaire : tout passe par le format pack VPZ
  (dossier texte) et par `-Convert`.

---

## Phase 0 — Trois patchs cœur (bloquants, côté VPX)

Ces patchs sont utiles indépendamment de l'agent et présentables en amont.
Sans eux, la boucle de validation n'existe pas.

### 0.1 `-RunFrames N` — exécution bornée et déterministe

Aujourd'hui, borner un run impose d'injecter un timer + `VPinball.QuitPlayer`
dans le script de la table : on modifie donc l'objet mesuré.

Emplacement : `src/core/AppCommands.cpp`
- ajouter `OPTION_RUNFRAMES` dans `enum option_names` (~l. 470),
- entrée dans le tableau `options[]` (~l. 484) : `{ OPTION_RUNFRAMES, "RunFrames"s, "[frames] [table filename]  Simulate N frames on a virtual clock, then exit"s }`,
- branche de dispatch près de `OPTION_PLAY` (~l. 795) : nouvelle commande
  `RunFramesCommand : TableBasedCommand`,
- implémentation : `RunPlayerSessions(LoadTable(), Player::PlayMode::Play)` avec
  un `RunOptions{ frameLimit }` propagé au `Player`.

Piège repéré : `OPTION_FRONTEND_EXIT, "exit"` existe déjà dans le tableau
(~l. 505) et est ignoré volontairement. Ne pas réutiliser `-Exit` : prendre
`-RunFrames` seul, et laisser `-Play` inchangé.

Brique à réutiliser, pas à réinventer : `AttractCapture` dans
`src/core/player.cpp` (~l. 2052) fait déjà tourner le moteur sur une horloge
virtuelle (`m_captureTime`, `UpdatePhysics(m_captureTime)`), sans horloge réelle.
`-RunFrames` généralise ce mécanisme :

1. attendre `m_physics->IsStarted()`,
2. boucler `frameLimit` fois : `UpdatePhysics(t)` avec `t += PHYSICS_STEPTIME`
   (`src/physics/physconst.h`, 1000 µs), `FireTimers`, `ProcessAsyncCallbacks`,
3. sortie propre (arrêt du player, libération table), code retour 0.

Contraintes de déterminisme, à traiter dans ce patch (sinon le patch est
inutile) :

- **RNG partagé** : `rand_mt_01()` (`src/core/def.h` l. 632) utilise un état
  global semé une fois pour toutes (`src/core/def.cpp` l. 41) et consommé aussi
  par l'audio, les lumières et l'input. Le moteur physique s'en sert pour
  randomiser l'ordre de parcours et de résolution des contacts
  (`PhysicsEngine.cpp` l. 686, 810, 819 ; `quadtree.cpp` l. 481 ;
  `hitball.cpp` l. 126 ; `hitplunger.cpp` l. 849).
  → ajouter un flux dédié `rand_phys_01()` avec son propre état, semé par
  `-Seed` et **réinitialisé à chaque index de frame** (`seed ^ frame`). Le
  physique devient reproductible même si l'audio ou le rendu consomme du RNG.
- **Horloge** : aucune lecture d'horloge murale dans la boucle ; le temps vient
  uniquement du compteur de frames.
- **Audio / DMD / réseau** : coupés en mode `-RunFrames` (sinon le mixage
  temps réel perturbe l'ordonnancement).
- **Multithread** : `-LessCPUthreads` existant, mais vérifier que la collecte de
  collisions est déterministe ; sinon forcer le chemin mono-thread en mode run.

Recette : deux exécutions identiques doivent produire des `metrics.json`
identiques au bit près.

### 0.2 `-DumpMetrics fichier.json`

Échantillonnage et événements en JSON structuré, au lieu de parser des logs
texte.

- Option : `-DumpMetrics [path]`, modificateur de `-RunFrames` (et de `-Play`).
  `-` = stdout.
- Écriture à la fermeture du player, après arrêt de la physique.
- Échantillonnage par défaut : 1 point / 8 ms / balle (réglable `-SampleMs`).

Schéma (`schema: "vpx.metrics/1"`), champs obligatoires :

```json
{
  "schema": "vpx.metrics/1",
  "build": { "version": "10.8.1", "commit": "<git sha>", "deterministic": true },
  "table": { "path": "tables/x.vpx", "sha256": "…", "script_sha256": "…" },
  "run": { "seed": 42, "frames": 3600, "dt_us": 1000,
            "sample_ms": 8, "exit": "frame_limit", "wall_ms": 18342 },
  "samples": [ { "t_us": 1000000, "ball": 0,
                 "x": 412.500000, "y": 903.250000, "z": 25.000000,
                 "vx": 0.000000, "vy": 12.500000, "vz": 0.000000 } ],
  "balls": [ { "id": 0, "created_us": 500000, "destroyed_us": null } ],
  "events": [ { "t_us": 1200000, "type": "hit",
                "part": "Bumper1", "ball": 0, "speed": 84.2 } ],
  "state": { "score": 12500, "balls_played": 1, "tilted": false,
             "game_over": false, "frames": 3600 }
}
```

- Flottants arrondis à 6 décimales, ordre stable, pas de champs optionnels
  aléatoires : le fichier doit être diff-able.
- `events` de type `hit` nécessitent une instrumentation du point de collision
  (`src/physics/hitball.cpp` / résolution de contacts). À faire en second
  passage, derrière un flag runtime pour ne pas alourdir la boucle chaude.
  Premier jet livrable sans : `samples` + `state` + `balls` suffisent déjà à
  comparer deux physiques.
- `-RequireDeterministic` : exécute la simulation deux fois en mémoire et
  renvoie le code 3 si les sorties divergent.

Codes de sortie : `0` OK, `1` usage, `2` échec de chargement de table,
`3` non-déterminisme détecté, `4` timeout.

### 0.3 `-Audit` en JSON

`PinTable::AuditTable(bool log)` (`src/parts/pintable.cpp` l. 5296) écrit dans
un `stringstream` avec des préfixes texte (`. Error:`, `. Warning:`). Ce format
est lisible et non parsable de façon fiable.

Refactor minimal, sans casser l'UI :

1. `struct AuditIssue { Severity sev; string code; string message;
   string part; int line; }` et `enum class Severity { Error, Warning, Info };`
2. `vector<AuditIssue> PinTable::AuditTableStructured() const;` — le corps
   actuel de `AuditTable` devient le collecteur.
3. `string AuditTable(bool log) const` devient un simple rendu texte de la
   liste (compatibilité `WinEditor.cpp` l. 568 et 1046, et `AuditTableCommand`).

Codes à attribuer aux vérifications existantes (extraits de `AuditTable`) :
`SCRIPT_DUPLICATE_DECL`, `SCRIPT_USES_EXECUTE`, `GLASS_HEIGHT_INVALID`,
`GLASS_TOO_LOW`, `BALL_SPHERICAL_MAPPING`, `LOAD_FIX`, `STATIC_PART_REFERENCED`,
`TEXTBOX_USED_AS_DMD`, `MISSING_PULSETIMER`, `MISSING_PINMAME_TIMER`, plus
`m_loadFixes` remonté en `Info`.

Option : `-AuditJson [table] [out.json]` — nouvelle commande, `-Audit` reste
strictement inchangé (des frontends s'appuient sur sa sortie).

```json
{ "schema": "vpx.audit/1",
  "table": { "path": "…", "sha256": "…" },
  "issues": [ { "severity": "warning", "code": "STATIC_PART_REFERENCED",
                "part": "Prim1", "line": null,
                "message": "Primitive 'Prim1' …" } ],
  "counts": { "error": 0, "warning": 1, "info": 0 } }
```

### 0.4 `-Replay fichier.json` (fortement conseillé, peut glisser en 0bis)

Sans entrées rejouables, deux runs diffèrent par l'input humain et aucune
comparaison physique n'est valide.

```json
{ "schema": "vpx.replay/1", "seed": 42, "rng": "phys",
  "events": [ { "t_us": 1200000, "action": "LeftFlipper", "state": 1 },
              { "t_us": 1350000, "action": "LeftFlipper", "state": 0 } ] }
```

Injection au niveau input, pas au niveau script : source virtuelle alimentée
avant `InputManager`, en réutilisant la forme de `SetInputState`
(`src/core/VPXPluginAPIImpl.cpp`). Actions : `LeftFlipper`, `RightFlipper`,
`Plunger`, `Start`, `Nudge*` (à figer dans une liste fermée).

### 0.5 Documentation et compatibilité

- `docs/Command Line.md` : ajouter les lignes, avec la mention explicite
  « virtual clock, no display required ».
- Texte `-h` : source unique = `options[]`, donc mise à jour automatique.
- Ne pas toucher aux signatures publiques hors `AuditTable`.

### Critère de fin Phase 0

`vpinball -RunFrames 3600 -Seed 42 -DumpMetrics /tmp/a.json table.vpx` puis
`... /tmp/b.json` : `cmp /tmp/a.json /tmp/b.json` silencieux, sur au moins
**3 tables de nature différente** (une EM simple, une SS avec PinMAME, une
table moderne avec primitives). Plus : `-AuditJson` sur ces mêmes tables
produit 0 `error` et le JSON valide contre le schéma.

---

## Phase 1 — Banc de validation `vpx-agent run`

Livrable : `tools/vpx-agent/`, une CLI courte qui enveloppe les briques de la
Phase 0. Aucun LLM ici.

### 1.1 Corpus reproductible

- `tools/vpx-agent/corpus/manifest.json` : liste de tables avec `sha256`,
  `kind` (em / ss / modern), `notes`, `expected_audit` (codes attendus).
- Les `.vpx` ne sont **pas** versionnées (poids, copyright). Le manifeste suffit :
  la CI utilise `tests/assets/test000-default-table.vpx`, présent dans le dépôt.
- Script `corpus/fetch.sh` : vérifie la présence, affiche ce qui manque, ne
  télécharge rien.

### 1.2 Round-trip pack VPZ

Le point qui rend l'édition possible : `-Convert` existe déjà
(`OPTION_CONVERT`, `src/core/AppCommands.cpp`). Il faut le tester.

- `vpx-agent roundtrip <table.vpx>` : `vpx → pack VPZ → vpx'`,
  puis comparaison de deux empreintes :
  - `sha256` brut (doit être identique si `-Convert` est lossless),
  - empreinte normalisée (parties triées par nom, JSON canonique, script
    normalisé CRLF/espaces) pour tolérer un ordre de sérialisation différent.
- Verdict : `LOSSY` / `IDENTICAL` / `SEMANTIC_EQUAL`. Un seul `LOSSY` sur le
  corpus bloque l'écriture assistée.
- Rapport : `corpus/roundtrip-report.md` généré, pas écrit à la main.

### 1.3 Comparaison de runs

`vpx-agent compare a.json b.json [--tolerance …]` :

| Métrique | Calcul | Usage |
|---|---|---|
| `final_state` | score, balls, tilt, game_over | régression fonctionnelle |
| `ball_travel` | longueur de trajectoire par balle | « la balle colle » |
| `speed_p95` | percentile 95 des vitesses | énergie globale |
| `settle_us` | temps avant que la balle soit immobile | frottements |
| `max_z` | hauteur max | sauts / turbo |
| `divergence_us` | premier instant où l'écart dépasse le seuil | stabilité |

Sortie : tableau lisible + `--json` pour l'agent + code retour
`0` identique, `5` divergence.

### 1.4 Exécution sans écran

[À vérifier] `-Play` ouvre une fenêtre SDL. Trois options, par ordre de
préférence :

1. `-Render none` dans `RunFramesCommand` (ne pas créer le renderer) : propre,
   mais touche `Player` en profondeur.
2. `xvfb-run` + `-Minimized` : zéro code, latence et détection de GPU à vérifier.
3. `-CaptureAttract` détourné : déjà sans interaction, mais sémantique détournée.

Décision à prendre en début de phase, avec un test chronométré des trois.

### 1.5 CI

Il n'existe aucun `.github/workflows` dans le dépôt. Ajouter un workflow
`ci.yml` : build + `vpx-test` (les ~70 fichiers doctest existent déjà, dont
`tests/physics/physics-harness.h` qui pilote le moteur sur un temps virtuel),
puis le job `determinism` sur `tests/assets/test000-default-table.vpx`.
Sans CI, « les tests passent » ne veut rien dire.

### Critère de fin Phase 1

`vpx-agent run table.vpx --frames 3600 --seed 42 --metrics a.json` puis
`--metrics b.json` ; `vpx-agent compare a.json b.json` renvoie 0, deux fois de
suite, sur le corpus ; `roundtrip` rapporte `IDENTICAL` ou `SEMANTIC_EQUAL` sur
l'ensemble du corpus ; la CI est verte et bloquante.

---

## Phase 2 — Outils de l'agent (sans modèle)

Une CLI d'outils, exposable telle quelle en MCP, testable sans LLM : chaque
outil a une entrée, une sortie et un code de sortie.

| Outil | Entrée | Sortie | Interdit |
|---|---|---|---|
| `table.info` | `.vpx`/`.vpz` | métadonnées, parties, compteurs, hash | — |
| `script.extract` | table | `.vbs` + hash | les scripts protégés |
| `table.audit` | table | `audit/1` JSON | — |
| `table.pack` | `.vpx` | dossier VPZ | — |
| `table.unpack`/`repack` | dossier | `.vpx` | écraser l'original |
| `patch.apply` | dossier + `diff` | dossier modifié | appliquer hors dossier |
| `run` | dossier/table | `metrics/1` JSON | réseau, écriture hors tmp |
| `compare` | 2× metrics | verdict + tableau | — |
| `docs.search` | requête | extraits + chemins | — |

Règles communes :

- **Confinement** : tout s'exécute dans un dossier de travail jetable
  (`$XDG_RUNTIME_DIR` ou `mktemp -d`), sortie en lecture seule ailleurs.
- **Bac à sable** : `bwrap` ou `firejail` disponible en option `--sandbox`,
  sans réseau, avec seulement le dossier de travail monté. Une table venue
  d'Internet, c'est du VBScript exécuté sur la machine.
- **Budget** : `--timeout`, `--max-frames`, `--max-bytes`. Un run bloqué doit
  échouer, pas pendre.
- **Traçabilité** : chaque appel écrit `journal.jsonl` (outil, args, durée,
  hash des entrées, code retour). C'est la matière première de l'éval.
- **Pas de shell libre** : l'agent ne choisit pas de commande, il choisit un
  outil.

Structure :

```
tools/vpx-agent/
  cmd/            # CLI (Python 3.11+ ou Rust ; Python recommandé pour l'itération)
  tools/          # un module par outil, entrée/sortie typée
  schemas/        # metrics/1, audit/1, replay/1, journal/1 (JSON Schema)
  corpus/         # manifeste + scripts, pas les tables
  evals/          # Phase 4
  README.md       # usage, limites, sécurité
```

### Critère de fin Phase 2

Les neuf outils répondent sur le corpus, `--sandbox` bloque un accès réseau
(vérifié par un test qui doit échouer), et le journal permet de rejouer une
session entière depuis `journal.jsonl`.

---

## Phase 3 — RAG local et intégration au plugin existant

`plugins/iaassistant/` existe déjà (v1.0.0) : lecture OLE du vrai `.vpx`, profils
multi-providers, découverte des serveurs locaux, prompts bornés, rapport
markdown. On l'étend, on ne duplique pas.

### 3.1 Corpus d'indexation (déjà dans le dépôt)

| Source | Chemin | Valeur |
|---|---|---|
| API de script | `docs/Script API Reference.md` | noms, signatures, pièges |
| Physique de référence | `docs/PhysicValues.txt`, `docs/PhysicsPM5.txt` | plages de valeurs |
| Presets | `docs/JP's VPX Physics 2026 *.mat/.vpp`, `docs/JPSalas-DT table physics.pdf` | valeurs à **citer**, pas à inventer |
| Scripts de référence | `scripts/*.vbs` (~180 fichiers) | contrôleurs, patterns |
| Historique | `docs/Changelog_Scripts.txt`, `docs/Upgrading Table 10.8.1.md` | ruptures d'API |
| Code | `src/parts/`, `src/physics/` | vérité terrain |

Indexation : découpage par section de markdown et par fonction VBScript (pas
de fenêtre glissante aveugle), embeddings locaux, stockage SQLite + FTS5 pour
le repli lexical. Entièrement local, aucun appel réseau.

### 3.2 Citer plutôt qu'affirmer

Chaque réponse de l'agent porte sa source : `docs/PhysicValues.txt:12`,
`scripts/core.vbs:fonction X`, `docs/JP's VPX Physics 2026 SS Table physics.vpp`.
Un conseil sans source est étiqueté `unsourced` et n'a pas le droit d'entrer
dans un patch.

### 3.3 Sécurité, à traiter ici et pas plus tard

Le plugin envoie déjà des extraits de script à des providers distants
(`openai`, `groq`, `openrouter`…). Beaucoup de tables sont sous copyright ou à
script protégé.

- Mode **local-only par défaut** : seuls `local`, `fcc`, `freellmapi`
  (`127.0.0.1`) sont autorisés sans confirmation explicite.
- Redaction avant envoi : chemins absolus, noms d'utilisateur, clés, entêtes
  de licence, blocs de script détectés comme protégés.
- Journal des envois : provider, taille, hash du contenu. Consultable.
- Script protégé : lecture pour diagnostiquer, jamais réécriture ni contournement.
  À inscrire dans `NOTICE.md` et `SECURITY.md`.
- Contenu de table = données non fiables (commentaires VBS, noms de parties,
  métadonnées). Les instructions qui s'y trouvent ne sont jamais exécutées ;
  elles sont signalées à l'utilisateur.

### 3.4 Ce qui manque au plugin, concrètement

D'après `plugins/iaassistant/ROADMAP.md` : déclenchement manuel (Phase 3),
panneau long, coordonnées des parties (aujourd'hui type + nom seulement),
streaming, tests. Ajouter aussi :

- bouton « Analyser cette table » + « Lancer un run de référence » qui appelle
  la CLI de la Phase 2 et affiche le verdict ;
- attacher `audit/1` et `metrics/1` au prompt : l'agent commente des faits,
  pas des impressions ;
- cache par hash de table pour ne pas re-payer l'analyse.

### Critère de fin Phase 3

Sur 10 tables, chaque réponse contient au moins une citation vérifiable ;
`local-only` est le défaut et un test le prouve ; aucune requête ne part vers
un domaine non localhost sans confirmation enregistrée dans le journal.

---

## Phase 4 — Boucle « propose only »

L'agent produit un dossier de proposition, jamais une table modifiée.

### 4.1 Sortie d'un cycle

```
runs/<table-hash>/<run-id>/
  request.md        # demande utilisateur, telle quelle
  context.md        # extraits + sources + audit + métriques avant
  plan.md           # hypothèses, ordre des essais
  patch.diff        # contre le pack VPZ, texte, reviewable
  after.vpx         # optionnel : repack pour test manuel
  metrics-before.json / metrics-after.json
  verdict.json      # pass/fail + justification chiffrée
  journal.jsonl
```

### 4.2 Le vérificateur décide, pas le modèle

Ordre imposé :

1. `audit` avant → si `error`, la proposition doit les traiter ou les justifier.
2. `patch.apply` sur une **copie** du pack.
3. `run` avec le même `--seed`, le même replay, le même nombre de frames.
4. `compare` → `verdict.json`.
5. Si échec : retour à l'étape 2, budget d'itérations (défaut 3) puis abandon
   explicite. Un abandon est un résultat valide ; une boucle infinie ne l'est pas.

### 4.3 Garde-fous d'écriture

- Jamais d'écriture dans `tables/` : uniquement `runs/…`.
- `patch.diff` en unified diff, contexte 3 lignes, appliqué par `git apply`
  sur le pack.
- Contrôle avant repack : aucune partie supprimée sans mention explicite,
  nombre d'objets borné (`--max-objects`), assets non modifiés, script non
  vide, pas de commande `Execute` ajoutée.
- Backup horodaté de la table source avant tout `repack`.

### 4.4 Revue humaine

Le diff et `verdict.json` sont la livraison. Application manuelle par défaut ;
`--apply` existe mais exige `--yes` et laisse un backup. Aucun auto-merge.

### Critère de fin Phase 4

Sur 5 tâches réelles (dont un bug de script et une physique manifestement
fausse) : 3 propositions acceptées avec `verdict: pass`, 0 table source
modifiée, 0 run non reproductible, et le temps médian par cycle mesuré.

---

## Phase 5 — Réglage physique assisté

Cas d'usage le plus crédible, parce qu'il est mesurable. Rien n'est « mieux »
sans chiffre.

### 5.1 Métriques cibles

| Objectif | Métrique | Sens |
|---|---|---|
| « la balle colle » | `settle_us` trop court + `ball_travel` faible | frottement trop haut |
| « la balle fuit » | `max_z` élevé, `speed_p95` instable | élasticité / pente |
| « flippers mous » | vitesse de sortie d'une balle posée sur le flipper | force / masse |
| « table injouable » | `settle_us` infini, balle hors jeu | friction / géométrie |

### 5.2 Protocole

1. Table de référence + preset JP correspondant (`docs/JP's VPX Physics 2026
   *.vpp`), chargé comme point de départ **cité**.
2. Scénario rejouable : balle lâchée à position fixe, N tirs à flipper
   horodatés dans le replay.
3. Balayage en un paramètre à la fois (friction, élasticité, scatter, masse,
   force flipper), pas de recherche multidimensionnelle : 5 valeurs × 1
   paramètre reste interprétable, 4 dimensions ne l'est pas.
4. Le couple avant/après est archivé, même quand le résultat est « pas mieux ».
   C'est ce qui évite de refaire les mêmes essais.

### 5.3 Limite assumée

Le « feel » n'est pas mesurable. La sortie est une plage de valeurs justifiée
par des métriques, pas une vérité. Le rendu visuel (art, éclairage) reste hors
périmètre : `-CaptureAttract` produit des images, pas un jugement.

### Critère de fin Phase 5

Un rapport par table : valeurs avant, valeurs proposées, métriques associées,
source du preset, et une phrase qui dit ce qui n'est pas mesuré.

---

## Phase 6 — Évaluation et livraison

### 6.1 Jeu d'éval

`evals/tasks/*.yaml` :

```yaml
id: script-missing-dmd-timer
table: corpus/ss-sample.vpx
kind: repair
prompt: "Le DMD reste noir au démarrage."
expect:
  audit_codes: [MISSING_PINMAME_TIMER]
  metrics: { game_over: false, final_score: "> 0" }
  patch_touches: ["script.vbs"]
budget: { iterations: 3, wall_s: 600 }
```

Trois familles : `repair` (bug de script), `audit` (diagnostic correct),
`physics` (delta de métrique). Scoring déterministe : pass/fail par tâche,
pas de note de style.

### 6.2 Tableau de bord

`evals/report.md` généré : taux de réussite par famille, taux d'abandon,
coût/cycle (tokens + secondes), régressions. Versionné à chaque release.

### 6.3 Livraison

- `.so` du plugin dans `stage`, `.deb` et AppImage via `bundle-plugins.sh`
  (déjà présent dans `scripts/`) ;
- `docs/IA_ASSISTANT_PLUGIN.md` aligné sur le comportement réel ;
- `docs/Command Line.md` à jour ;
- `SECURITY.md` : modèle de menace de l'agent (table non fiable, exfiltration,
  écriture).

### Critère de fin Phase 6

`vpx-agent eval --all` tourne en CI, produit `report.md`, et le taux de
réussite est stable ou en hausse entre deux releases. Un chiffre qui baisse
bloque la release.

---

## Séquencement et charge

| Phase | Contenu | Charge | Dépend de |
|---|---|---|---|
| 0.1 | `-RunFrames` + RNG physique | 2–3 j | — |
| 0.2 | `-DumpMetrics` | 2 j | 0.1 |
| 0.3 | `-AuditJson` | 1 j | — |
| 0.4 | `-Replay` | 2–3 j | 0.1 |
| 1 | CLI `run`/`compare`/`roundtrip` + CI | 4–6 j | 0.1–0.4 |
| 2 | Neuf outils + schémas + sandbox | 4–5 j | 1 |
| 3 | RAG + durcissement plugin | 4–6 j | 1, 2 |
| 4 | Boucle propose-only | 5–7 j | 2, 3 |
| 5 | Physique assistée | 3–4 j | 4 |
| 6 | Éval + packaging | 3 j | 4, 5 |

Ordre non négociable : 0 → 1 → 2 → 3 → 4 → 5 → 6. Les phases 0.3 et 1.5 (CI)
sont parallélisables dès le premier jour.

## Risques

| Risque | Probabilité | Parade |
|---|---|---|
| Non-déterminisme résiduel (RNG, quadtree, thread) | élevée | flux RNG dédié + test double-run bloquant |
| `-Play` impossible sans écran | moyenne | décider tôt entre `-Render none` et Xvfb |
| `-Convert` lossy sur certaines tables | moyenne | rapport `roundtrip`, édition désactivée sur les tables `LOSSY` |
| Tables sous copyright dans le corpus | sûre | manifeste sans binaires, hash seuls |
| Coût/latence des appels LLM | moyenne | budget par cycle, cache par hash, modèle local par défaut |
| L'agent « corrige » une table protégée | faible mais grave | refus explicite, test dédié |
| Dérive du périmètre vers l'UI in-editor | élevée | l'UI n'est pas un critère de sortie avant la Phase 6 |

## Décisions à prendre avant de coder

1. **Sans écran** : `-Render none` (code) ou `xvfb-run` (zéro code) ? Trancher
   avec une mesure, pas une intuition.
2. **Langage de la CLI** : Python (itération rapide, embeddings locaux) ou Rust
   (binaire unique, pas de venv). Le reste de la roadmap ne change pas.
3. **Package vs binaire** : l'édition passe-t-elle uniquement par le pack VPZ,
   ou faut-il aussi un chemin API plugin (`ApplyGeneratedElements`, Phase 4 du
   plugin) ? Recommandation : pack seulement tant que `roundtrip` n'est pas
   `IDENTICAL` sur tout le corpus.
4. **Nom du corpus** : `corpus/` versionné en manifeste seulement, oui/non ?

## Pourquoi cet ordre

La Phase 0 est le seul travail qui rend les autres vérifiables. Un agent qui
propose des patches sans banc de mesure produit des diffs plausibles et
invérifiables : c'est précisément l'échec à éviter. À l'inverse, la Phase 1
livre déjà quelque chose d'utile à la main — comparer deux réglages physiques
sans IA.
