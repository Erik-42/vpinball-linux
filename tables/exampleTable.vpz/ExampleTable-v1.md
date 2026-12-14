# Table1

| | |
|---|---|
| Fichier | `ExampleTable-v1.vpz` |
| Format | VPZ (pack) |
| Elements | 372 |
| Script | 648 lignes |
| Provider | fcc |
| Modele | claude-haiku-5-5 |
| Genere le | 2026-12-14 01:29 |

> Press C to enable manual Ball Control via the arrow keys and B

## Analyse

- **Layout cohérent mais générique** : 372 éléments bien répartis (179 primitives, 50 surfaces, 18 rampes), mais structure typique d'une table "template" fuzzel/jpsalas sans identité de design propre.
- **Gameplay minimaliste** : scoring linéaire (10/100/500 pts), 5 bumpers, cibles toggle, aucun mode, multiball, jackpot ni progression — très pauvre pour 3 billes.
- **Script faible côté logique** : `Gate_Hit` kick sans condition, `sw9_Hit` à `sw6_Hit` dupliqués (copier-coller), pas de gestion Tilt effective, `EndBall` ne vérifie pas `Tilted`.
- **Bugs/risques** : `Sub Gate_Hit` sans parenthèses (style VB6, fragile), `msgbox` de debug dans `playfield_mesh_Hit` à retirer, `BIP` non décrémenté si bille perdue hors Drain.
- **Manques notables** : pas de `cGameName` (pas de ROM/DOF réel), pas de highscore persistant, pas de gestion `BallsPerGame` variable, pas de règles de fin de partie (Game Over figé sans reset crédits).

---
Rapport genere par IA Assistant (VPinball Linux) — Erik-42 / Basille_Corp (https://basillecorp.dev/)
