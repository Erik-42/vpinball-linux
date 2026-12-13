# IA Assistant Plugin

Plugin d'assistance IA pour Visual Pinball X sous Linux (MsgPlugin `IAAssistant`).
Il lit la table réellement ouverte et envoie un contexte structuré à un modèle local
(Ollama) ou à une API compatible OpenAI.

## Fonctionnalités actuelles

- **Lecture réelle des tables**
  - `.vpx` / `.vpt` : conteneur OLE (`GameStg/GameData`, `GameStg/GameItem*`, `TableInfo/*`)
  - `.vpz` : pack zip **ou** dossier décompressé (`table.json`, `parts/`, `script.vbs`)
  - Métadonnées : nom, version, auteur, description
  - Script VBS : extrait (lignes réelles comptées, contenu borné pour le prompt)
  - Parties : type et nom de chaque élément (Bumper, Flipper, Light, Ramp, …)
  - Ressources : nombre d'images, de sons, de collections
  - Scripts protégés/chiffrés détectés (`SECB`) : le contenu n'est pas envoyé
- **Analyse IA** au démarrage de partie (`AutoAnalyze`) : le contexte part en tâche de fond,
  une notification résume la réponse, la réponse complète va au log du plugin.
- **Clients** : Ollama local, FreeLLM, OpenAI, FCC (via `curl`, aucune dépendance libcurl).

## Limites connues

- Les coordonnées des éléments ne sont pas extraites des `.vpx` (affichées seulement pour les packs `.vpz`).
- Le script envoyé est un extrait (1200 caractères en local, 8000 en distant).
- Aucune écriture dans la table : le plugin suggère, il n'applique pas encore de modifications.
- Un seul appel IA à la fois (les requêtes locales sont sérialisées par Ollama).

## Providers

| Profil | Provider | Endpoint par défaut | Modèle par défaut |
|--------|----------|---------------------|-------------------|
| `local` | `local` | Ollama, `http://127.0.0.1:11434` | `llama3.1:latest` |
| `freellmapi` | `freellmapi` | `http://127.0.0.1:3001/v1` (routeur FreeLLMAPI) | `auto` |
| `fcc` | `fcc` | `http://127.0.0.1:8082/v1` (free-claude-code) | `claude-haiku-5-5` |
| `openai` | `openai` | `https://api.openai.com/v1` | `gpt-4o-mini` |

Alias acceptés dans le champ `Provider` : `free-claude-code`, `claude-code`, `fcc-server`
→ `fcc` ; `ollama` → `local` ; `freellm-api` → `freellmapi`.

Pour `local`, aucune clé n'est nécessaire ; le plugin vérifie qu'Ollama répond
(`/api/tags`) avant d'envoyer la requête. `fcc` accepte aussi les appels sans clé
(son serveur local n'en demande pas) ; `freellmapi` et `openai` exigent une clé.

## Configuration

Réglages exposés dans VPX (F12 → Plugins) : `Profil`, `Provider`, `API Base URL`,
`API Key`, `Model`, `Modèles détectés`, `Analyze table on game start`.

### Profils (plusieurs providers configurés en parallèle)

`Profil` est la configuration active. Chaque profil garde son fournisseur, son URL, sa
clé et son modèle : changer de profil réapplique ces quatre valeurs aux champs
`Provider` / `API Base URL` / `API Key` / `Model`, et les champs édités sont réécrits
dans le profil actif à chaque rechargement.

Quatre profils sont créés au premier lancement : `local`, `freellmapi`, `fcc`, `openai`.
Pour en ajouter un, dupliquez une entrée `profiles` du fichier de configuration (ou
éditez `Provider` puis sauvez : le profil actif prend le nouveau fournisseur).

`Modèles détectés` liste les modèles du **profil actif** : Ollama `/api/tags` en local,
`/models` du fournisseur sinon (clé envoyée si elle existe). Choisir une entrée recopie
le nom dans `Model`, qui reste la valeur de référence — utile pour saisir un modèle absent
de la liste. La liste est construite au chargement du plugin : après un changement de
profil ou un `ollama pull`, relancez VPX pour la rafraîchir.
Vérification sans VPX : `./plugins/iaassistant/tools/iaassistant-cli models`.

Fichier : `~/.config/vpinball/iaassistant.conf` (droits `0600`)

```json
{
  "active_profile": "fcc",
  "profiles": [
    { "name": "local", "provider": "local", "api_base_url": "", "api_key": "", "model": "llama3.1:latest" },
    { "name": "freellmapi", "provider": "freellmapi", "api_base_url": "http://127.0.0.1:3001/v1", "api_key": "", "model": "auto" },
    { "name": "fcc", "provider": "fcc", "api_base_url": "http://127.0.0.1:8082/v1", "api_key": "", "model": "claude-haiku-5-5" },
    { "name": "openai", "provider": "openai", "api_base_url": "", "api_key": "", "model": "gpt-4o-mini" }
  ],
  "api_provider": "fcc",
  "api_base_url": "http://127.0.0.1:8082/v1",
  "api_key": "",
  "model": "claude-haiku-5-5",
  "max_tokens": 320,
  "temperature": 0.3,
  "timeout_seconds": 240
}
```

Les champs plats (`api_provider`, `api_base_url`, `api_key`, `model`) dupliquent le profil
actif : un ancien fichier sans `profiles` est migré automatiquement au chargement.

En local, le plugin borne le budget de réponse (160–256 tokens) et le budget de script
pour rester dans un temps de réponse acceptable sur CPU.

## Utilisation

1. Ouvrir une table dans l'éditeur ou lancer une partie.
2. F12 → Plugins → activer **IA Assistant**, choisir le provider et le modèle.
3. Activer `AutoAnalyze` : à chaque démarrage de partie, le plugin analyse la table.

Le résultat s'affiche en notification courte ; le texte complet est écrit dans le log VPX.

## CLI de test (sans VPX)

```bash
./plugins/iaassistant/tools/build-cli.sh

# Ce que le plugin lit réellement dans la table
./plugins/iaassistant/tools/iaassistant-cli dump   tables/exampleTable.vpz
./plugins/iaassistant/tools/iaassistant-cli dump   "tables/Bumper (1977).vpx"

# Prompt exact qui serait envoyé (aucun appel modèle)
./plugins/iaassistant/tools/iaassistant-cli prompt "tables/Bumper (1977).vpx"

# Appels réels (Ollama doit tourner : ollama serve)
IA_PROVIDER=local ./plugins/iaassistant/tools/iaassistant-cli suggest "tables/Bumper (1977).vpx"
IA_PROVIDER=local ./plugins/iaassistant/tools/iaassistant-cli ask "Explique LeftFlipper en 2 phrases"
```

Variables : `IA_PROVIDER`, `IA_MODEL`, `IA_BASE_URL`, `IA_API_KEY`.

## Architecture

```
plugins/iaassistant/
├── ia_assistant.cpp     # MsgPlugin, settings, hook game-start, notifications
├── ai_client.cpp        # Config JSON + clients HTTP (curl) + construction des prompts
├── table_analyzer.cpp   # orchestration : fichier → TableAnalysis
├── table_reader.cpp     # formats : OLE (.vpx/.vpt) via POLE, packs .vpz via miniz
├── common.h             # types partagés (Config, TableAnalysis, IClientAI)
├── plugin.cfg           # id IAAssistant → IAAssistantPluginLoad
└── tools/               # CLI de test (build-cli.sh + iaassistant_cli.cpp)
```

Dépendances : POLE (lecture OLE) et miniz (lecture zip), toutes deux déjà dans `third-party/`.

## Compiler

```bash
cmake --build build --target IAAssistantPlugin -j"$(nproc)"
# → build/plugins/iaassistant/plugin-iaassistant.so
```

Copier `plugin-iaassistant.so` + `plugin.cfg` dans le dossier `plugins/iaassistant/`
de l'installation VPX (à côté du binaire).

## Feuille de route

Voir [ROADMAP.md](../plugins/iaassistant/ROADMAP.md) : prochaine étape = actions
manuelles en cours d'édition (bouton/menu) et application des suggestions dans la table.

## Licence

GPL-3.0-or-later — voir `LICENSE` du projet.
