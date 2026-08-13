# Journal des versions

Le projet suit le versionnage sémantique `MAJEURE.MINEURE.CORRECTIF`. Depuis la 1.1.0, la version est définie une seule fois dans `project(... VERSION ...)` et propagée à l’interface, à la CLI et aux métadonnées Windows par `configure_file`.

## 1.1.3 — 2026-08-13

### Corrigé

- **ADB et le mode root étaient désactivés sur les clones LDPlayer** (`basicSettings.adbDebug: 0`, `basicSettings.rootMode: false` hérités du modèle). Le transfert de fichiers vers Android ne pouvait donc pas fonctionner : `adb devices` ne voyait aucun appareil. La configuration du clone est désormais corrigée après la copie, avant le démarrage. Le modèle maître n'est jamais modifié.
- **La suppression d'un clone LDPlayer était lancée avant son arrêt effectif**, ce qui laissait une instance résiduelle d'environ 3 Go et faisait réapparaître une instance par défaut. L'arrêt réel est maintenant attendu avant la suppression.

### Ajouté

- **Retrait automatique du verrouillage d'écran Android** sur les clones LDPlayer. Un schéma ou un code hérité du modèle rendait la machine jetable inutilisable, et un schéma est stocké haché : il est impossible de le retrouver pour l'afficher. Le verrou est donc supprimé (`adb root` puis effacement de `gatekeeper.*.key`, `locksettings.db` et `lockscreen.disabled`), suivi d'un redémarrage du framework Android. L'opération est ignorée si aucun verrou n'est présent.

## 1.1.2 — 2026-08-13

### Corrigé

- **`ldconsole copy` réussit en renvoyant un code de sortie non nul.** L'instance était bien créée mais le lancement était déclaré en échec, `provider_ref` restait vide et le clone devenait orphelin dans LDPlayer. Le succès du clonage est désormais vérifié en relisant `list2`, pas en se fiant au code de sortie.
- **Une session dont le clonage a échoué ne pouvait plus jamais être arrêtée ni nettoyée.** `provider_ref` étant vide, `ldconsole quit --name ""` répondait « player don't exist » et l'erreur empêchait d'atteindre `clear_session` : le seul recours était d'éditer les fichiers à la main. L'arrêt et la destruction retrouvent maintenant le clone à partir de l'identifiant de session, y compris sous son ancien nom, et n'échouent plus quand il n'y a rien à supprimer.
- Arrêt et destruction rendus idempotents : « n'existe pas », « déjà éteinte » et équivalents VMware, VirtualBox et LDPlayer sont traités comme un succès.
- La suppression LDPlayer est confirmée par relecture de la liste au lieu du code de sortie.
- Noms de clones raccourcis et purement alphanumériques (`Dragon_5426689C00`) : les anciens noms de 30 caractères issus de l'identifiant complet approchaient les limites des moteurs.
- Les codes de sortie négatifs s'affichent signés (`-1001`) au lieu de `4294966295`.
- Le panneau ÉTAT n'annonce plus « Clone temporaire actif » quand aucun clone n'a été créé.

## 1.1.1 — 2026-08-13

### Ajouté

- Signature sonore à l’ouverture et à la fermeture, générée en mémoire (accord do-mi-sol, 0,72 s, aucun fichier embarqué) : jouée 1,3 s après l’affichage de la fenêtre, et à l’envers à la fermeture. Portée depuis `Lks_CS2_KM_UM`. La fenêtre est masquée immédiatement à la fermeture et le processus ne se termine qu’une fois le son écoulé.
- La pastille de la barre latérale affiche `LKS` et ouvre https://www.github.com/Leksa667 au clic, avec survol, curseur main et anneau de focus clavier.

### Modifié

- Ajout de la licence MIT (`LICENSE`).
- Suppression des commentaires dans `src/` et `tests/`. Les points qui évitaient une régression sont conservés dans la section « Pièges connus » de `docs/ARCHITECTURE.md`.

## 1.1.0 — 2026-08-13

### Corrigé

- **Perte définitive de session.** `Session` ne mémorisait pas son moteur : lorsqu’un modèle était retiré, `make_provider` retombait silencieusement sur l’adaptateur LDPlayer et pilotait un clone VMware ou VirtualBox avec `ldconsole`. La session devenait impossible à arrêter ou à nettoyer. Le moteur est désormais persisté dans la session (schéma `active.session` v2, lecture rétro-compatible) et `make_provider(Unknown)` renvoie `nullptr`.
- **Corruption silencieuse de la configuration.** Les fichiers étaient écrits par `std::wofstream` sans conversion : tout caractère hors Latin-1 dans un nom ou un chemin faisait passer le flux en échec et tronquait `templates.tsv` au milieu. Toutes les entrées/sorties passent par de l’UTF-8 explicite, avec repli OEM/ANSI à la lecture pour migrer les fichiers existants.
- **Gel définitif de l’application.** `run_process` attendait les moteurs avec `WaitForSingleObject(INFINITE)` ; un `vmrun` bloqué figeait le thread de travail et `WM_CLOSE` refusait ensuite de quitter. Chaque commande a maintenant un délai maximal, le processus est terminé au dépassement et l’erreur est explicite.
- **Diagnostics inexploitables.** La sortie des moteurs était ignorée, ne laissant que « code 255 ». `stdout` et `stderr` sont capturés par tube, les dernières lignes sont jointes au message d’erreur et au journal.
- **Identifiants en collision.** `make_id` avait une résolution d’une seconde ; deux imports rapprochés produisaient le même identifiant de modèle. Il combine désormais millisecondes, compteur atomique et identifiant de processus.
- Les clones VMware restaient dans l’inventaire Workstation après nettoyage : `vmrun deleteVM` est appelé, en symétrie du `unregistervm --delete` de VirtualBox.
- `ldconsole push` échouait au premier fichier faute de dossier distant : `/sdcard/Download/DragonDrop` est créé avant tout transfert.
- Le nom de machine VirtualBox est lu dans le XML du `.vbox` au lieu d’être déduit du nom de fichier.
- Le glisser-déposer copiait les fichiers sur le thread de dessin, figeant l’interface sur un gros transfert.

### Ajouté

- **Bouton de langue français / anglais** avec drapeaux tracés en vectoriel (aucun emoji, net à tout DPI). Toute l’interface, les messages et les erreurs des moteurs passent par une table de chaînes unique. Le choix est mémorisé dans `settings.ini`. Raccourci `Ctrl+L`.
- **Création de machine depuis l’application** (`Créer`, `Ctrl+N`) et depuis la CLI (`create`) : nom, moteur, système invité, vCPU, mémoire, disque, image ISO et démarrage sans réseau. VirtualBox via `createvm`/`createmedium`/`storageattach`, LDPlayer via `ldconsole add`, VMware par génération du `.vmx` et `vmware-vdiskmanager`.
- **Détection automatique des machines déjà installées** (`Détecter`, CLI `detect`) : inventaire VMware, `VBoxManage list vms` et `ldconsole list2`, ajoutées en un clic sans passer par le sélecteur de fichiers.
- **Mode snapshot** en alternative au clone lié : `revertToSnapshot` / `snapshot restore` redémarre une machine propre en quelques secondes au lieu de plusieurs minutes. Le nettoyage ne supprime jamais la machine maître dans ce mode.
- **Édition d’un modèle** (`Modifier`, `F2`) : nom, vCPU, mémoire, mode de lancement et réseau.
- `cpu`, `ram_mb` et `offline` sont enfin appliqués au démarrage (`modifyvm --cpus/--memory/--nic1`, clés `.vmx`, `ldconsole modify`). Le mode hors ligne coupe réellement la carte réseau.
- **Filtre de recherche** sur la liste des machines (`Ctrl+F`).
- **Mode portable** : un fichier `portable.txt` à côté de l’exécutable place les données dans `Data\` au lieu de `%LOCALAPPDATA%`.
- CLI complétée : `detect`, `create`, import LDPlayer (`--provider ldplayer`), `launch --snapshot`, moteur affiché par `status`.

### Modifié

- **Détection des moteurs par le registre**, les variables d’environnement puis les chemins connus, au lieu de chemins codés en dur. Une installation VirtualBox, VMware ou LDPlayer hors du disque `C:` est maintenant reconnue.
- **L’élévation UAC n’est plus exigée par défaut** (`-DDVM_ELEVATE=ON` pour la rétablir) : les moteurs n’en ont pas besoin dans le cas nominal et l’invite à chaque démarrage était inutile.
- `resources/app.manifest` est réellement embarqué (DPI par moniteur, chemins longs) ; il n’était référencé par aucune cible.

### Optimisé

- La mise en page n’est plus reconstruite à chaque `WM_MOUSEMOVE` : un indicateur de péremption la limite aux vrais changements, et les largeurs de texte DirectWrite sont mémorisées au lieu d’allouer un `IDWriteTextLayout` par bouton et par image.
- Le pinceau de dégradé est conservé entre les images au lieu d’être recréé à chaque rendu.
- Les ombres portées passent de sept à quatre bandes, sans différence perceptible.
- La détection d’un moteur est mémorisée par adaptateur au lieu d’être refaite à chaque commande.

## 1.0.3 — 2026-08-12

### Modifié

- Interface entièrement réécrite en Direct2D/DirectWrite : composition GPU, design system centralisé (`src/ui_theme.hpp`), primitives de rendu réutilisables (`src/ui_render.*`). Aucun contrôle Win32 classique n'est plus utilisé.
- Barre de titre personnalisée avec zones de redimensionnement natives, Snap Layouts Windows 11 et boutons min/agrandir/fermer intégrés.
- Nouvelle navigation latérale à trois vues : Machines, Session, Diagnostic.

### Ajouté

- Animations 60 fps pilotées par un timer d'image : survol, sélection, transition de vue, apparition des notifications.
- Exécution des opérations longues (clone, démarrage, arrêt, nettoyage) sur un thread dédié avec barre de progression indéterminée et libellé d'étape.
- Vue Session détaillée : état, identifiant, clone, dossier d'échange et zone de dépôt guidée.
- Vue Diagnostic : moteurs détectés avec chemins d'exécutables et emplacements gérés.
- Prise en charge DPI par moniteur V2 avec recalcul complet de la mise en page.
- Navigation clavier complète : Tab, flèches, Page haut/bas, Entrée, Échap, Suppr, F5, Ctrl+O et raccourcis 1 à 9.
- Icônes Segoe Fluent Icons avec repli automatique sur Segoe MDL2 Assets.

### Corrigé

- L'interface ne se fige plus pendant la création ou la suppression d'un clone.
- Le glisser-déposer est explicitement autorisé malgré l'élévation UAC (`ChangeWindowMessageFilterEx`).
- La fermeture est refusée tant qu'une opération de session est en cours.

## 1.0.2 — 2026-08-12

### Ajouté

- README GitHub complet : fonctionnalités, compatibilité, démarrage, CLI, compilation, sécurité, contribution et roadmap.
- Tutoriel guidé pour valider un premier test sans échantillon dangereux.
- Interface modernisée avec thème sombre Windows, angles arrondis, Segoe UI Variable, état vide et actions contextuelles.
- Rotation automatique du journal local à 1 Mio.
- Fichier `.gitignore` adapté au projet C++/CMake.

### Optimisé

- Réduction des allocations lors de la lecture du registre de modèles.
- Réutilisation de l’adaptateur moteur pendant un dépôt multi-fichiers.
- Désactivation des commandes impossibles selon l’état de la session.

### Modifié

- Version produit, fichier, CLI et interface alignée sur `1.0.2`.
- L'exécutable demande désormais explicitement une élévation UAC au démarrage (`requireAdministrator`).

## 1.0.1 — 2026-08-12

### Ajouté

- Montage réel du dossier `Exchange` sous le nom `DragonDrop` pour VMware et VirtualBox.
- Transfert des fichiers LDPlayer vers `/sdcard/Download/DragonDrop` avec `ldconsole push`.
- Actions permettant d’ouvrir Exchange et de retirer un modèle sans supprimer sa VM maître.
- Diagnostic enrichi avec chemins des moteurs détectés et version visible dans l’interface.
- Métadonnées Windows de version sur l’exécutable.
- Documentation d’architecture, d’extension et de publication.

### Corrigé

- Une erreur de suppression VirtualBox ou LDPlayer n’est plus considérée comme un succès.
- Validation stricte des extensions VMware et VirtualBox.
- Rejet et journalisation des lignes de configuration malformées.
- Vérification du succès des écritures atomiques de configuration et de session.
- L’import LDPlayer utilise maintenant l’instance maître `0`, au lieu du nom erroné de l’exécutable.
- Le manifeste de sécurité d’une session est créé avant sa publication comme session active.

### Sécurité

- Les chemins de session sont validés avant toute écriture ou suppression.
- Retirer un profil ne touche jamais aux fichiers de la machine maître.

## 1.0.0 — 2026-08-12

- Première version : dashboard Win32, CLI, adaptateurs VMware/VirtualBox/LDPlayer, session unique, clones temporaires, glisser-déposer et nettoyage protégé.
