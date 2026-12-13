# Roadmap — IA Assistant (`plugins/iaassistant`)

Dernière mise à jour : 2026-12-13

## État actuel (bilan)

### Fait (Linux)

| Zone | Détail |
|------|--------|
| MsgPlugin | `IAAssistantPluginLoad` / `Unload` |
| `plugin.cfg` | Format MsgPlugin + `plugin-iaassistant.so` |
| Build | Cible CMake `IAAssistantPlugin` → `.so` |
| Settings | Profil (multi-providers), Provider, URL, clé, modèle, AutoAnalyze |
| Profils | `local`, `freellmapi`, `fcc`, `openai` côte à côte : URL/clé/modèle par profil, migration auto des anciens fichiers |
| Fournisseurs | Menu `Fournisseur` : serveurs locaux détectés + `groq`, `openrouter`, `mistral`, `deepseek`, `together`, `cerebras`, `xai`, `gemini`, `openai` ; `custom` pour un id libre |
| Mode auto | `Model = auto` : modèle rapide choisi dans le catalogue (embeddings/média écartés), mis en cache par endpoint |
| Rapport | Analyse réussie → `<nom de la table>.md` dans le dossier de la table |
| Clé API | Test de connexion à la saisie ; succès → liste des modèles reconstruite et ré-enregistrée sans redémarrage |
| Affichage | Notifications en colonne à droite + panneau IA ancré à droite (binaire VPX) |
| Config JSON | `~/.config/vpinball/iaassistant.conf` load/save (`active_profile` + `profiles[]`, champs plats en miroir, `0600`) |
| Clients IA | local Ollama, FreeLLMAPI (`:3001`), free-claude-code (`:8082`), OpenAI via `curl` CLI |
| Découverte | Ports IA connus + ports en écoute (`/proc/net/tcp`) sondés ; modèles étiquetés par serveur ; choisir un modèle règle provider + URL de base |
| Découverte | Scan des ports IA connus + ports en écoute (`/proc/net/tcp`), modèles étiquetés par serveur, choix d'un modèle → provider + URL de base |
| Lecture `.vpx`/`.vpt` | Conteneur OLE : `TableInfo/*`, `CODE` (script), `GameItem*` (type + nom), compteurs images/sons/collections |
| Lecture `.vpz` | Pack zip **ou** dossier : `table.json`, `parts/`, `script.vbs` |
| Prompts | Métadonnées + répartition des parties + noms + extrait de script borné |
| UX minimale | Notification de progression + aperçu, réponse complète au log |

### Reste à faire

| Zone | Détail |
|------|--------|
| Phase 3 | Action manuelle (menu/bouton) + panneau résultats long (OverlayUI) |
| Phase 4 | `ApplyGeneratedElements` (écriture parts) |
| Phase 5 | Tests automatisés (CLI) + checklist de livraison |
| Coordonnées | Extraire positions/tailles des `GameItem*` (aujourd’hui nom + type seulement) |
| Streaming | Afficher la réponse au fil de l’eau (NDJSON Ollama) |
```mermaid
flowchart LR
  subgraph done [Fait]
    D1[Modèle + prompts]
    D2[Clients HTTP brouillon]
    D3[CMake + docs]
  end
  subgraph blocked [Bloquant]
    B1[MsgPlugin Load/Unload]
    B2[plugin.cfg libraries]
    B3[Build .so Linux]
  end
  subgraph next [Ensuite]
    N1[Config + settings]
    N2[Analyse table réelle]
    N3[UI Overlay / notifs]
    N4[Appliquer JSON → table]
  end
  done --> blocked --> next
```

---

## Roadmap

### Phase 0 — Socle Linux chargeable (P0) ✅

Fait : MsgPlugin Load/Unload, `plugin.cfg`, build `.so`, settings, config JSON,
clients via `curl`, analyse VPZ basique, notifs game-start. Linux-only.

### Phase 1 — Config & providers (P0/P1) ✅

Fait :

1. `Config::load` / `save` (JSON sous `~/.config/vpinball/iaassistant.conf`, `0600`).
2. Settings via `msgApi->RegisterSetting` (profil, provider, URL, clé, modèle, AutoAnalyze).
3. Client **local Ollama** (`/api/generate`, `/api/tags`).
4. Clients OpenAI-compatibles : `fcc` (free-claude-code), `freellmapi`, `openai`.
5. Clé non requise pour `local` et `fcc` (serveur local), requise pour `openai`/`freellmapi`.
6. **Profils multiples** : `active_profile` + `profiles[]` (nom, provider, URL, clé, modèle),
   bascule depuis le menu `Profil`, migration transparente des anciens fichiers plats,
   alias `free-claude-code` → `fcc`.

**Critère de fin** : un appel réel vers Ollama local retourne du texte dans les logs / notif.

Reste : édition/création de profils depuis l'UI (aujourd'hui via le JSON ou en éditant
`Provider`), rafraîchissement du menu des modèles sans redémarrer VPX (il est construit au
chargement du plugin).

### Phase 2 — Contexte table réel (P1) ✅

Fait :

1. Chemin table via `VPXPluginAPI` (`GetTableInfo`).
2. `.vpz` : `table.json` + `parts/` lus depuis un zip ou un dossier.
3. `.vpx` / `.vpt` : lecture OLE — script VBS (`CODE`), métadonnées (`TableInfo/*`),
   parties (`GameItem*` : type + nom), compteurs d’assets, détection script protégé.
4. `TableAnalyzer` ne renvoie plus de stub pour ces formats.
5. Prompts structurés avec budget de script adapté au provider.

Reste : positions/tailles des parties (les `GameItem*` n’exposent que type + nom ici).

### Phase 3 — UX in-editor (P1/P2)

1. Actions exposées : Analyze / Suggest / Generate (menu plugin ou scriptable COM-like).
2. Feedback : `PushNotification` + panneau OverlayUI (résumé markdown / JSON).
3. Raccourci clavier si l’API le permet ; sinon commande LiveUI.
4. Gestion erreurs réseau / timeout / JSON invalide (messages clairs).

État : notification de progression (« 345 éléments, 1925 lignes de script »), aperçu en
notification, réponse complète dans le log. Manque : déclenchement manuel et panneau long.

**Critère de fin** : depuis une table ouverte, lancer une analyse et lire le résultat sans quitter VPX.

### Phase 4 — Écriture / génération (P2)

1. Schéma JSON stable pour éléments générés (aligné VPZ `parts`).
2. `ApplyGeneratedElements` : créer / patcher parts en live edit **ou** écrire un patch fichier (safer).
3. Mode « suggestion seulement » vs « appliquer » (confirmation utilisateur).
4. Garde-fous : pas d’écrasement sans backup ; limite du nombre d’objets.

**Critère de fin** : génération d’au moins un bumper/target appliqué (ou fichier patch) sur une table de test.

### Phase 5 — Qualité & livraison (P2/P3)

1. Tests : client HTTP mock ; parseur VPZ unitaire ; smoke Ollama optionnel.
2. Inclure le `.so` dans stage / `.deb` / AppImage (`bundle-plugins.sh`).
3. Aligner `docs/IA_ASSISTANT_PLUGIN.md` sur le comportement réel (retirer CLI inventée si absente).
4. NOTICE / README mis à jour (statut « chargeable Linux »).

**Critère de fin** : plugin documenté, packagé, test smoke manuel checklist.

---

## Hors scope (pour l’instant)

- Port complet de l’UI Win32 DialogBox
- Génération complète d’une table AAA (meshes, sons, art)
- Entraînement de modèles ; hébergement d’API propriétaire
- Remplacement de PinMAME / PUP / DMD

## Ordre de travail recommandé

`Phase 0 → 1 → 2 → 3 → 4 → 5`

Prochaine action concrète : **Phase 3** — déclencher l’analyse à la demande depuis
l’éditeur (menu plugin / action) et afficher la réponse complète (panneau ou
notifications successives), puis Phase 4 (application des suggestions).
