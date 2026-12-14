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
| `fcc` | `fcc` | `http://127.0.0.1:8082/v1` (free-claude-code) | `claude-haiku-5-5` |
| `freellmapi` | `freellmapi` | `http://127.0.0.1:3001/v1` (routeur FreeLLMAPI) | `auto` |
| `openai` | `openai` | `https://api.openai.com/v1` | `gpt-4o-mini` |

Autres fournisseurs proposés dans le menu `Fournisseur` (le port local est celui détecté) :
`lmstudio`, `llamacpp`, `vllm`, `kobold`, `jan`, `gpt4all`, `openwebui`, `sglang`, puis les
services hébergés `groq`, `openrouter`, `mistral`, `deepseek`, `together`, `cerebras`, `xai`,
`gemini`. Choisir « custom » laisse le champ `Provider` libre pour un identifiant maison.

Alias acceptés dans le champ `Provider` : `free-claude-code`, `claude-code`, `fcc-server`
→ `fcc` ; `ollama` → `local` ; `freellm-api` → `freellmapi`.

Pour `local`, aucune clé n'est nécessaire ; le plugin vérifie qu'Ollama répond
(`/api/tags`) avant d'envoyer la requête. `fcc` accepte aussi les appels sans clé
(son serveur local n'en demande pas) ; `freellmapi` et `openai` exigent une clé.

## Configuration

Réglages exposés dans VPX (F12 → Plugins) : `Profil`, `Fournisseur`, `Provider`,
`API Base URL`, `API Key`, `Model`, `Modèles détectés`, `Analyze table on game start`.

`Fournisseur` est le raccourci de choix : il bascule sur le profil qui détient ce
fournisseur (créé au besoin) et règle `Provider` + `API Base URL`. `Provider` reste
éditable pour un identifiant absent de la liste.

### Rapport Markdown à côté de la table

Après une analyse réussie, le plugin écrit `<nom de la table>.md` **dans le dossier de la
table** (`Bumper (1977).vpx` → `Bumper (1977).md`) : métadonnées lues dans la table,
provider et modèle utilisés, date, puis la réponse complète sous `## Analyse`. Une
notification donne le chemin du fichier. Si le dossier n'est pas accessible en écriture,
l'analyse continue sans rapport.

Le rapport se relit dans l'éditeur : **Tools → Table Report…** (grisé tant qu'aucun
rapport n'existe) l'affiche en Markdown, avec un bouton **Reload** après une nouvelle
analyse.

### Test de la clé et rafraîchissement des modèles

Dès qu'une **API Key** est saisie, le plugin la teste en arrière-plan (`/models`, ou
`/api/tags` pour Ollama, 8 s max) :

- clé valide → notification « clé validée », et la liste `Modèles détectés` est
  reconstruite à partir de ce que le provider propose puis ré-enregistrée auprès de
  VPX (`RegisterSetting`), sans redémarrer ;
- clé refusée → notification avec la raison renvoyée par le service (`Invalid API key`,
  `401`…), la liste reste inchangée.

`Profil` et `Fournisseur` s'adaptent : choisir un fournisseur bascule sur le profil qui
le détient ; sinon le profil actif est renommé avec le nom du fournisseur choisi.

### Affichage côté droit

Les notifications du plugin sont affichées en colonne à **droite** de l'écran (largeur
max 38 %, texte aligné à gauche) et le panneau in-game `IA Assistant` s'ouvre ancré au
bord droit : la partie centrale du playfield reste visible. Ces deux points sont dans le
binaire VPX (`src/ui/live/NotificationOverlay.cpp`, `src/ui/live/IAAssistantUI.cpp`) et
nécessitent donc une recompilation de l'application, pas seulement du `.so`.

### Mode `auto`

`Model = auto` (entrée « Auto (le serveur choisit) » du menu `Modèles détectés`) laisse le
plugin choisir un modèle rapide dans le catalogue du fournisseur : les modèles
d'embedding/audio/image sont écartés, puis `haiku` > `flash` > `mini` > `instant` >
`sonnet` > modèles 3B–8B, les alias `vendeur/modèle` étant pénalisés. Résultat typique :
`claude-haiku-5-5` pour fcc, le modèle local pour Ollama. Le choix est mis en cache par
endpoint et le modèle retenu apparaît dans `iaassistant-cli ask` (`modele résolu: …`).

### Profils (plusieurs providers configurés en parallèle)

`Profil` est la configuration active. Chaque profil garde son fournisseur, son URL, sa
clé et son modèle : changer de profil réapplique ces quatre valeurs aux champs
`Provider` / `API Base URL` / `API Key` / `Model`, et les champs édités sont réécrits
dans le profil actif à chaque rechargement.

Quatre profils sont créés au premier lancement : `local`, `freellmapi`, `fcc`, `openai`.
Pour en ajouter un, dupliquez une entrée `profiles` du fichier de configuration (ou
éditez `Provider` puis sauvez : le profil actif prend le nouveau fournisseur).

### Découverte des serveurs IA du poste

`Modèles détectés` n'est plus limité au profil actif : le plugin sonde les serveurs IA
joignables sur la machine et agrège leurs modèles. Chaque entrée est étiquetée
`modèle — serveur` (ex. `llama3.1:latest — local`, `claude-opus-5-5 — fcc`).

Ports connus testés automatiquement : `11434` (Ollama, API native `/api/tags`), `8082`
(free-claude-code), `3001` (FreeLLMAPI), `1234` (LM Studio), `8080` (llama.cpp / LocalAI),
`8000` (vLLM), `5000` (text-generation-webui / TabbyAPI), `5001` (KoboldCpp), `1337` (Jan),
`4891` (GPT4All), `3000` (Open WebUI), `30000` (SGLang). Les autres ports en écoute sont
aussi sondés (`/v1/models`) : un serveur sur un port inhabituel apparaît sous
`custom:<port>`. Les services non-IA courants (SSH, DNS, CUPS, PostgreSQL, MySQL, Redis,
Mongo) sont ignorés et la sonde est bornée à ~1 s.

**Choisir un modèle règle son endpoint** : le plugin bascule sur le profil qui sert ce
modèle (créé au besoin, ex. `custom:1234`), met à jour `Provider` et `API Base URL`, puis
écrit le tout dans la configuration. Plus besoin de saisir l'URL à la main.

`discover_local` (défaut `true`) dans le fichier de configuration désactive le scan des
ports non standard. La liste est construite au chargement du plugin : après un changement
de profil, un `ollama pull` ou le démarrage d'un nouveau serveur, relancez VPX pour la
rafraîchir. Le champ `Model` reste éditable pour un nom absent de la liste.

Vérification sans VPX :

```bash
./plugins/iaassistant/tools/iaassistant-cli models     # modèles + serveur d'origine
./plugins/iaassistant/tools/iaassistant-cli discover   # serveurs détectés et leur nombre de modèles
```

Fichier : `~/.config/vpinball/iaassistant.conf` (droits `0600`)

```json
{
  "active_profile": "fcc",
  "discover_local": true,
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

### Fenêtre de chat (éditeur et jeu)

**Tools → IA Assistant → Open Chat…** ouvre le panneau de discussion, disponible
dans l'éditeur comme en partie. Il se présente comme le chat d'une application de
bureau :

- les messages sont des bulles alignées à droite pour vous, à gauche pour
  l'assistant, chacune avec son auteur et l'heure ;
- le champ de saisie accepte plusieurs lignes : **Entrée** envoie le message,
  **Maj+Entrée** (ou Ctrl+Entrée) ajoute une ligne ;
- pendant la génération, la saisie est désactivée et « L'assistant écrit… »
  s'affiche sous les messages ;
- la barre d'outils joint le contexte de la table ou la sélection courante au
  prochain message, demande une analyse ou des suggestions d'amélioration,
  copie la dernière réponse, l'exécute comme script VBS de la table, applique
  ses actions à la table (bouton ⚡), ou vide la conversation (et le contexte
  joint).

Le contexte joint est rappelé au-dessus des messages avec sa taille. Les textes
de la fenêtre suivent la langue de l'éditeur (Préférences → Interface → Langue).

### Préférences de l'assistant dans l'éditeur

**Tools → IA Assistant → Preferences…** remplace le passage obligé par la page
F12 : on y choisit le provider (Ollama, LM Studio, llama.cpp, OpenAI, Groq,
OpenRouter, Mistral, DeepSeek…), le point d'accès, la **clé API**, le modèle
(bouton **Lister les modèles** qui interroge le point d'accès), la température,
les jetons maximum, le délai et la découverte des serveurs locaux. Les connexions
sont enregistrées comme **profils** nommés dans
`~/.config/vpinball/iaassistant.conf` (droits 0600, clé comprise) : l'éditeur et
la page F12 lisent le même fichier, et un enregistrement s'applique au message
suivant sans redémarrer.

### Actions sur la table

Chaque requête part avec les métadonnées de la table, la liste des éléments
(nom, type, position), les collections et le script ; le modèle est invité à
répondre avec un bloc `json` dès qu'il modifie quelque chose. Le bouton ⚡ de la
barre d'outils applique ce bloc à la table ouverte :

- `set_table_info` : nom, auteur, version, date de sortie, email, site, blurb,
  description, règles et informations personnalisées (page **F12 → Table Info**) ;
- `set_script` : le script VBS complet de la table ;
- `add_part`, `move_part`, `rename_part`, `delete_part` : n'importe quel type
  d'élément de l'éditeur (`bumper`, `light`, `trigger`, `surface`, `flipper`,
  `target`, `kicker`…), créé, déplacé ou supprimé par l'éditeur lui-même ;
- `set_table_setting` : un réglage de table par groupe et propriété
  (`{"group":"Physics","prop":"Gravity","value":9.8}`).

Les modifications marquent la table comme modifiée (**Enregistrer** les écrit) et
le chat indique le nombre d'actions appliquées, puis la liste des échecs (aucune
table ouverte, élément inconnu, table verrouillée…).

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
