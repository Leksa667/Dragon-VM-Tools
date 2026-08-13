# Architecture et maintenabilité

## Principes

Dragon VM Tools sépare cinq responsabilités :

1. `core` possède les types, chemins, stockage atomique UTF-8, journalisation et lancement de processus avec délai maximal et capture de sortie.
2. `providers` traduit le cycle générique d’une session vers chaque moteur de virtualisation.
3. `strings` porte l’unique table de libellés français / anglais.
4. `ui` présente le dashboard et ne connaît aucune commande propre à un moteur. Il repose sur `ui_theme` (jetons de design) et `ui_render` (primitives Direct2D/DirectWrite).
5. `main` expose la CLI et choisit CLI ou interface graphique.

Cette séparation permet d’ajouter un moteur sans modifier la persistance ni les règles de suppression.

## Contrat d’un moteur

Un nouvel adaptateur implémente `IVmProvider` : détection, validation du modèle, clonage, démarrage, arrêt, transfert facultatif, destruction, et éventuellement inventaire (`discover`) et création (`create`). Il doit respecter ces invariants :

- ne jamais supprimer le modèle maître ; en mode `Snapshot`, le restaurer sans jamais le détruire ;
- écrire uniquement dans `Session::root` en mode `Clone` ;
- conserver dans `provider_ref` l’identifiant nécessaire à l’arrêt et la destruction ;
- traiter une commande non démarrée, expirée ou de code de sortie non nul comme un échec (`ProcessResult::ok()`) ;
- appeler le garde-fou de destruction commun avant toute suppression ;
- construire ses messages avec `describe_failure`, qui joint les dernières lignes de la sortie du moteur ;
- ne jamais écrire de littéral visible par l’utilisateur : passer par un identifiant de `DVM_STRINGS`.

`make_provider(Provider::Unknown)` renvoie délibérément `nullptr` : aucun appelant ne doit se retrouver à piloter un moteur arbitraire. Une session porte son propre moteur (`Session::provider`) afin de rester gouvernable même si son modèle a été retiré.

Pour enregistrer un moteur, ajouter sa valeur à `Provider`, ses conversions, sa fabrique dans `make_provider`, sa détection dans `detect_all`, puis des tests avec un faux exécutable CLI. Aucun `switch` de moteur ne doit apparaître dans l’interface.

## Données et compatibilité

- Toutes les lectures et écritures passent par `read_text` / `write_text_atomic`, en UTF-8. La lecture retombe sur OEM puis ANSI pour migrer les fichiers écrits avant la 1.1.0. Ne jamais réintroduire `std::wofstream` : sa conversion par défaut tronque silencieusement le fichier au premier caractère hors Latin-1.
- `templates.tsv` commence par une version de schéma (`v2`, 10 colonnes). Les champs sont nettoyés avant écriture ; un lecteur `v1` (8 colonnes) reste accepté.
- `active.session` est un pointeur atomique vers l’unique session active (9 lignes ; 7 lignes acceptées en lecture pour la compatibilité).
- chaque répertoire de session contient `.dragon-session`, condition obligatoire à sa suppression ;
- un futur schéma doit conserver un lecteur pour `v1` et migrer par écriture dans un fichier temporaire, puis remplacement atomique ;
- les chemins racines résident dans `%LOCALAPPDATA%\DragonVMTools` et ne doivent jamais être calculés depuis une entrée non fiable.

## Scalabilité

- Les moteurs sont des adaptateurs sans état et peuvent ultérieurement être chargés depuis des modules séparés.
- Les opérations lentes (clone, démarrage, arrêt, destruction) s’exécutent sur un thread dédié et renvoient leur progression par `WM_APP` ; l’UI reste réactive et refuse la fermeture tant qu’un travail est en cours.
- Si plusieurs sessions deviennent nécessaires, remplacer `active.session` par un index versionné ; ne pas retirer les manifestes individuels.
- Le téléchargement et la création ISO doivent former des services distincts, testables sans UI, avec empreintes SHA-256 et sources officielles configurées dans un catalogue signé/versionné.
- La configuration TSV convient à la V1 ; au-delà de relations multiples (snapshots, artefacts, historique), migrer vers SQLite avec transactions et version `user_version`.

## Couche de présentation

- `ui_theme.hpp` centralise couleurs, rayons, espacements et lissage d’animation. Aucune couleur littérale ne doit apparaître ailleurs.
- `ui_render.*` encapsule la fabrique Direct2D, les formats DirectWrite (avec repli de familles de polices) et les primitives : surfaces arrondies, contours, cercles, dégradés, ombres, texte tronqué et paragraphes.
- `build_layout` produit à la fois les zones de test de pointage et les boutons dessinés : dessin et interaction ne peuvent donc pas diverger. Il n’est rejoué que lorsque `layout_dirty` est posé (redimensionnement, DPI, changement de vue, de données, de sélection, de survol de carte, défilement), jamais à chaque `WM_MOUSEMOVE` : il mesure du texte et cette mesure était le principal coût par image.
- Les largeurs DirectWrite sont mémorisées par police dans `Renderer`, le pinceau de dégradé est conservé entre les images, et les drapeaux sont tracés en vectoriel plutôt que rendus depuis une police emoji.
- Les libellés proviennent tous de `tr()`. Ajouter une chaîne se fait en une ligne dans `DVM_STRINGS`, qui génère l’énumération et les deux tables : elles ne peuvent pas se désynchroniser.
- Toutes les tailles sont exprimées en DIP ; le facteur d’échelle est porté par `ID2D1HwndRenderTarget::SetDpi`.
- Une image n’est calculée que lorsqu’une animation est active ; le timer s’arrête ensuite de lui-même.

## Pièges connus

Le code ne porte pas de commentaires ; ces quelques points, qui ont déjà coûté une régression, sont documentés ici.

- Dans `main.cpp`, `windows.h` doit être inclus **avant** `shellapi.h` : ce dernier utilise des types qu’il ne déclare pas et un tri alphabétique des `#include` casse la compilation.
- Ne jamais réintroduire `std::wofstream` / `std::wifstream` : leur conversion par défaut échoue au premier caractère hors Latin-1 et tronque le fichier silencieusement. Tout passe par `read_text` / `write_text_atomic`.
- Un binaire `/SUBSYSTEM:WINDOWS` démarre sans handles standard. Après `AttachConsole`, il faut réinstaller la sortie ; une sortie déjà redirigée doit être respectée plutôt que remplacée par `CONOUT$`.
- `build_layout` mesure du texte : ne jamais le rappeler inconditionnellement depuis `WM_MOUSEMOVE`, poser `layout_dirty`.
- Les opérations qui peuvent durer (copie de fichiers, commandes moteur) ne s’exécutent jamais sur le thread de dessin ; elles passent par `run_job`.

## Qualité et sécurité

- Compiler avec `/W4`, `/permissive-`, C++20 et runtime statique.
- Tester les guillemets Windows, chemins Unicode, configuration corrompue, codes de sortie moteurs et limites de suppression.
- Ne jamais inclure mots de passe, jetons ou chemins sensibles dans les diagnostics exportés.
- Une VM avec NAT n’est pas une frontière absolue contre du code hostile ; le produit doit continuer à l’indiquer.
