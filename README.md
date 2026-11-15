# Dragon VM Tools

![C++](https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus)
![Windows](https://img.shields.io/badge/Windows-10%20%7C%2011%20x64-0078D4?style=for-the-badge&logo=windows11)
![Direct2D](https://img.shields.io/badge/UI-Direct2D-E23237?style=for-the-badge)
![Build](https://img.shields.io/badge/build-Release-2EA44F?style=for-the-badge)
![Providers](https://img.shields.io/badge/providers-VMware%20%7C%20VirtualBox%20%7C%20LDPlayer-FF9900?style=for-the-badge)
![License](https://img.shields.io/badge/license-MIT-brightgreen?style=for-the-badge)
![Author](https://img.shields.io/badge/by-Leksa667-8A2BE2?style=for-the-badge)

**Launch, create and destroy disposable Windows, Linux and Android test machines from one fast native dashboard.**

> Version **1.1.7** · no installer, no account, no telemetry

![Dragon VM Tools](docs/screenshot.png)

[Français](#français) · [English](#english)

---

## Français

Dragon VM Tools est un lanceur Windows natif et portable pour les développeurs qui ont besoin, plusieurs fois par jour, d’une machine de test propre : la créer, y déposer un binaire, le tester, puis tout jeter sans jamais toucher à la machine maître.

```text
Créer ou détecter → Lancer un clone jetable → Déposer les fichiers → Tester → Arrêter → Nettoyer
```

### Fonctionnalités

- Dashboard sombre en Direct2D, exécutable autonome, sans compte ni télémétrie
- **Interface bilingue français / anglais**, bascule instantanée par le bouton drapeau (`Ctrl+L`)
- **Création de machine depuis l’application** : nom, moteur, système invité, vCPU, mémoire, disque, image ISO, démarrage sans réseau
- **Détection automatique** des machines VMware, VirtualBox et LDPlayer déjà installées
- Adaptateurs VMware Workstation, Oracle VirtualBox et LDPlayer 9
- Deux modes de lancement : **clone lié** (isolation maximale) ou **snapshot** (redémarrage propre en quelques secondes)
- Glisser-déposer vers le partage `DragonDrop` propre à chaque session, transfert Android inclus
- Mode **hors ligne** réellement appliqué : la carte réseau du clone est coupée
- Clones LDPlayer prêts à l’emploi : ADB et root activés sur le clone, verrouillage d’écran Android retiré automatiquement
- **Images officielles téléchargées depuis l’application** : Windows 11 Enterprise Eval, Windows Server 2022 Eval, Ubuntu et Debian, version résolue automatiquement et empreinte SHA-256 vérifiée quand l’éditeur en publie une
- Filtre de recherche, édition des modèles, lancement au clavier (`1`-`9`, `Entrée`), double-clic et CLI automatisable
- Arrêt propre, nettoyage confirmé et protection stricte des chemins supprimés
- Diagnostic des moteurs, configuration atomique en UTF-8 et récupération des entrées corrompues

### Démarrage rapide

1. Lancez `DragonVMTools.exe`.
2. Cliquez sur **Détecter** si vous avez déjà des VM, ou sur **Créer** pour en fabriquer une depuis une ISO.
3. Sélectionnez le modèle et cliquez sur **Lancer la session**.
4. Déposez vos fichiers sur le dashboard, ouvrez-les dans `DragonDrop` côté invité.
5. Après le test, cliquez sur **Arrêter**, puis **Nettoyer**.

Le tutoriel détaillé bilingue se trouve dans [Premier test / First test](docs/FIRST_TEST.md).

### Raccourcis

| Touche | Action |
|---|---|
| `1`-`9` | Sélectionner une machine |
| `Entrée` | Lancer la session |
| `F2` | Modifier le modèle sélectionné |
| `Suppr` | Retirer le modèle du lanceur |
| `Ctrl+N` | Créer une machine |
| `Ctrl+O` | Importer un fichier de machine |
| `Ctrl+F` | Filtrer la liste |
| `Ctrl+L` | Changer de langue |
| `F5` | Actualiser |



---

## English

Dragon VM Tools is a lightweight Windows launcher for developers who repeatedly need a clean VM, a quick file transfer and a safe reset. It keeps master machines untouched, creates temporary clones through the installed hypervisor, and centralizes the whole workflow in one portable executable.

## Supported providers

| Provider | Template | Clone mechanism | Snapshot mode | Create from ISO | File transfer |
|---|---|---|---|---|---|
| VMware Workstation | `.vmx` | `vmrun clone … linked` | `revertToSnapshot` | `.vmx` + `vmware-vdiskmanager` | Shared folder `DragonDrop` |
| Oracle VirtualBox | `.vbox` | `clonevm --options link` | `snapshot restore` | `createvm` + `createmedium` | Shared folder `DragonDrop` |
| LDPlayer 9 | Instance name/index | `ldconsole copy` | - | `ldconsole add` | Push to `/sdcard/Download/DragonDrop` |

Executables are located through the Windows registry, then environment variables, then well-known install paths - installs outside `C:` are detected. A missing provider never prevents the application from starting.

## Command line

Launching without arguments opens the dashboard. The same workflow is scriptable:

```powershell
DragonVMTools.exe version
DragonVMTools.exe doctor
DragonVMTools.exe detect
DragonVMTools.exe install vbox
DragonVMTools.exe images
DragonVMTools.exe image 0
DragonVMTools.exe list
DragonVMTools.exe template import "D:\VMs\Windows 11 Clean\Windows 11.vmx"
DragonVMTools.exe template import 0 --provider ldplayer
DragonVMTools.exe create --name "Win11 Test" --provider vbox --iso "D:\ISO\win11.iso" --cpu 4 --ram 8192 --disk 80
DragonVMTools.exe launch <template-id> --file "D:\Builds\MyApp.exe"
DragonVMTools.exe launch <template-id> --snapshot
DragonVMTools.exe status
DragonVMTools.exe stop
DragonVMTools.exe cleanup
```

Exit codes:

| Code | Meaning |
|---:|---|
| `0` | Success |
| `2` | Invalid command, profile or input |
| `3` | Provider or prerequisite missing |
| `4` | Another session is already active |
| `5` | Provider, storage or process operation failed |

## Build from source

Requirements: Windows 10/11 x64, Visual Studio 2022 Build Tools with *Desktop development with C++*, CMake 3.24+, Windows SDK.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Ninja, from an x64 Developer Command Prompt:

```powershell
cmake -S . -B build-msvc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-msvc --parallel
ctest --test-dir build-msvc --output-on-failure
```

The Release build links the static MSVC runtime, so the executable is self-contained. UAC elevation is **not** required by default; rebuild with `-DDVM_ELEVATE=ON` if your setup needs it.

## Data and safety model

Application data lives under `%LOCALAPPDATA%\DragonVMTools`, or in `Data\` next to the executable when a `portable.txt` file is present:

```text
DragonVMTools/
├── templates.tsv       Versioned template registry (UTF-8)
├── settings.ini        Interface language
├── active.session      Atomic pointer to the active session
├── dragon.log          Rotating local diagnostic log
├── Machines/           Machines created by the application
├── Downloads/
└── Sessions/
    └── <session-id>/
        ├── .dragon-session
        └── Exchange/
```

Cleanup is refused unless the target sits below the managed `Sessions` root **and** its `.dragon-session` manifest matches the session identifier exactly. Removing a template from the dashboard only removes its launcher entry; it never deletes the master VM. In snapshot mode the master machine is reverted, never deleted.

> [!WARNING]
> A VM and NAT reduce exposure but are not an absolute security boundary against hostile code. Use the offline mode for untrusted samples, keep the hypervisor updated, disable unnecessary host integration, and do not expose personal folders or credentials to the guest.

## Project structure

```text
src/core.*          Data model, UTF-8 persistence, paths, logs, process runner with timeouts
src/providers.*     Provider contract and hypervisor adapters
src/strings.*       Single French/English string table
src/net.*           Official image catalog, WinHTTP download, SHA-256 verification
src/ui.*            Native Direct2D dashboard
src/ui_render.*     Direct2D/DirectWrite primitives, cached measurements, vector flags
src/main.cpp        GUI/CLI entry point
resources/          Application icon, manifest and versioned resource script
tests/              Storage, encoding, safety and process regression tests
docs/               Architecture, tutorial and release procedure
```

Read [Architecture and scalability](docs/ARCHITECTURE.md) before adding a provider. Release history lives in [Version.txt](Version.txt); maintainers follow [the release checklist](docs/RELEASING.md).

## Contributing

Issues and focused pull requests are welcome. Keep provider-specific commands behind `IVmProvider`, preserve the deletion invariants, add every user-visible string to `DVM_STRINGS` in both languages, add regression tests for storage or lifecycle changes, and make sure a Release build passes with `/W4` and no warnings.

When reporting a bug, include the provider and version, the guest OS, reproduction steps, and the relevant redacted lines from `dragon.log`. Never publish VM credentials or private host paths.

## Roadmap

- Multiple concurrent sessions
- Cancellation of long-running operations
- Live session state polling (detect a guest shut down from inside)
- Download manager restricted to official ISOs with SHA-256 verification
- Provider integration test harness and signed releases

## License

Released under the [MIT License](LICENSE) - use, modify and redistribute freely, including commercially, as long as the copyright notice is kept.

VMware Workstation, Oracle VirtualBox and LDPlayer are third-party products governed by their own licenses. Dragon VM Tools only drives their public command-line tools; it bundles and redistributes none of them.
