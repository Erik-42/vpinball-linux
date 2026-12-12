# Roadmap — IA Assistant (`plugins/iaassistant`)

Dernière mise à jour : 2026-12-02

## État actuel (bilan)

### Fait (Linux)

| Zone | Détail |
|------|--------|
| MsgPlugin | `IAAssistantPluginLoad` / `Unload` |
| `plugin.cfg` | Format MsgPlugin + `plugin-iaassistant.so` |
| Build | Cible CMake `IAAssistantPlugin` → `.so` |
| Settings | Provider, URL, clé, modèle, AutoAnalyze |
| Config JSON | `~/.config/vpinball/iaassistant.conf` load/save |
| Clients IA | local Ollama, FreeLLM, OpenAI, FCC via `curl` CLI |
| Analyse VPZ | Lecture `table.json` + `parts/` + extrait `script.vbs` |
| UX minimale | Notifications à l’ouverture de table |

### Reste à faire

| Zone | Détail |
|------|--------|
| Phase 2+ | Parse `.vpx` binaire / `.vpz` zip ; scripts complets |
| Phase 3 | OverlayUI / panneau résultats long ; action manuelle Analyze |
| Phase 4 | `ApplyGeneratedElements` (écriture parts) |
| Phase 5 | Tests automatisés + inclusion packages |
| Packaging | Inclure le `.so` dans stage/deb/AppImage (bundle) |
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

### Phase 1 — Config & providers (P0/P1)

1. Implémenter `Config::load` / `save` (JSON sous `~/.config/vpinball/iaassistant.conf`).
2. Enregistrer settings via `msgApi->RegisterSetting` (provider, URL, clé, modèle, timeout).
3. Finir client **local Ollama** (`/api/chat` ou `/v1/chat/completions`).
4. Client OpenAI optionnel (même schéma chat completions).
5. Ne pas exiger de clé pour `local` ; clé optionnelle pour FreeLLM selon provider.

**Critère de fin** : un appel réel vers Ollama local retourne du texte dans les logs / notif.

### Phase 2 — Contexte table réel (P1)

1. Via `VPXPluginAPI` : chemin table, nom, mode live/edit.
2. Pour `.vpz` : lire `table.json` + liste `parts/` (types / noms / positions).
3. Pour `.vpx` : au minimum extraire le script VBS ; parser éléments en itération 2.
4. Brancher `TableAnalyzer` sur ces données (supprimer les stubs hardcodés).
5. Prompts structurés (analyse / suggestions) avec budget tokens.

**Critère de fin** : analyse d’`exampleTable` liste des parts réelles.

### Phase 3 — UX in-editor (P1/P2)

1. Actions exposées : Analyze / Suggest / Generate (menu plugin ou scriptable COM-like).
2. Feedback : `PushNotification` + panneau OverlayUI (résumé markdown / JSON).
3. Raccourci clavier si l’API le permet ; sinon commande LiveUI.
4. Gestion erreurs réseau / timeout / JSON invalide (messages clairs).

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

Prochaine action concrète : **Phase 0** (MsgPlugin + `.so` Linux).
