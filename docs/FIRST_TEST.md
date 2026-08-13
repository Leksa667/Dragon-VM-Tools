# Premier test avec Dragon VM Tools

Ce tutoriel valide le parcours complet sans exécuter de programme dangereux. Comptez environ cinq minutes si une VM maître est déjà prête.

## 1. Préparer une machine maître

Choisissez VMware Workstation, VirtualBox ou LDPlayer 9.

Pour VMware/VirtualBox :

1. Créez une petite VM Windows ou Linux.
2. Installez VMware Tools ou VirtualBox Guest Additions.
3. Vérifiez que la VM démarre normalement.
4. Éteignez-la complètement — ne la laissez pas suspendue.
5. Créez un snapshot nommé par exemple `Clean`.

Pour LDPlayer : utilisez l’instance `0` comme instance maître et fermez-la avant le test.

## 2. Vérifier les prérequis

Lancez `DragonVMTools.exe`, puis cliquez sur **Diagnostic**. Le moteur choisi doit apparaître avec `OK` et son chemin. En CLI :

```powershell
.\DragonVMTools.exe doctor
```

Un moteur absent n’est pas une erreur globale : installez-le ou utilisez l’un des moteurs détectés.

## 3. Importer le modèle

1. Cliquez sur **Importer**.
2. Sélectionnez le `.vmx` VMware, le `.vbox` VirtualBox, ou `dnplayer.exe` pour LDPlayer.
3. Le modèle apparaît dans la liste. Le chiffre à gauche est son raccourci clavier.

L’import en CLI est également possible pour VMware et VirtualBox :

```powershell
.\DragonVMTools.exe template import "D:\VMs\Test Clean\Test Clean.vmx"
.\DragonVMTools.exe list
```

## 4. Créer un fichier de test inoffensif

Sur le bureau, créez `dragon-test.txt` contenant :

```text
Dragon VM Tools transfer test
```

Ce fichier sert uniquement à vérifier le transfert hôte → invité.

## 5. Lancer et transférer

1. Sélectionnez le modèle.
2. Cliquez sur **Lancer**, double-cliquez sur le modèle, ou appuyez sur son chiffre puis `Entrée`.
3. Attendez l’ouverture de la fenêtre de la VM.
4. Glissez `dragon-test.txt` sur le dashboard.

Dans VMware/VirtualBox, recherchez le partage `DragonDrop` dans le système invité. Dans LDPlayer, le fichier arrive dans `/sdcard/Download/DragonDrop`.

Vous pouvez aussi cliquer sur **Exchange** pour ouvrir le dossier hôte de la session.

## 6. Valider le test

Dans la VM :

1. Ouvrez `dragon-test.txt`.
2. Modifiez son contenu ou créez un autre fichier dans la VM.
3. Vérifiez que la VM maître n’est pas ouverte et n’a pas été modifiée.

## 7. Arrêter et nettoyer

1. Cliquez sur **Arrêter** et attendez l’arrêt propre de la VM.
2. Cliquez sur **Nettoyer**.
3. Confirmez uniquement après avoir récupéré tout résultat utile depuis `Exchange`.

Le clone et son dossier temporaire sont supprimés. Le modèle maître reste intact et peut servir au prochain test.

## Dépannage rapide

- **Clone impossible** : éteignez complètement le maître et créez un snapshot propre.
- **DragonDrop absent dans la VM** : installez ou mettez à jour les outils invités.
- **Une session existe déjà** : utilisez **Arrêter**, puis **Nettoyer**, ou contrôlez avec `status`.
- **LDPlayer ne reçoit pas le fichier** : attendez la fin du démarrage Android puis redéposez le fichier.
- **L’application refuse le nettoyage** : ne supprimez pas manuellement `.dragon-session`; consultez `dragon.log` avant toute intervention.

---

# First test with Dragon VM Tools

This walkthrough validates the complete workflow with a harmless text file. It takes about five minutes when a master VM is ready.

## 1. Prepare a master machine

For VMware or VirtualBox, create a small Windows/Linux VM, install VMware Tools or Guest Additions, shut it down completely and create a clean snapshot. For LDPlayer, close instance `0`; it is used as the default master.

## 2. Check the provider

Open Dragon VM Tools and select **Diagnostic**, or run:

```powershell
.\DragonVMTools.exe doctor
```

Your selected provider should report `OK` and its executable path.

## 3. Import and launch

1. Select **Importer**.
2. Choose the master `.vmx`, `.vbox`, or LDPlayer executable.
3. Select the new entry and press **Lancer**, double-click it, or use its numeric shortcut.
4. Wait for the disposable clone to start.

## 4. Test file transfer

Create `dragon-test.txt` on the host with this harmless content:

```text
Dragon VM Tools transfer test
```

Drop it onto the dashboard. VMware and VirtualBox expose it through the `DragonDrop` shared folder; LDPlayer receives it in `/sdcard/Download/DragonDrop`. The **Exchange** button opens the host-side session folder.

## 5. Stop and clean

Open the text file in the guest, then select **Arrêter**. Once the guest is stopped, select **Nettoyer** and confirm. The disposable clone is removed while the master remains intact.

## Quick troubleshooting

- **Clone fails:** fully power off the master and create a clean snapshot.
- **DragonDrop is missing:** install or update the provider guest tools.
- **A session already exists:** use **Arrêter**, then **Nettoyer**, or inspect `status`.
- **LDPlayer transfer fails:** wait until Android has finished booting and drop the file again.
- **Cleanup is refused:** do not manually remove `.dragon-session`; inspect `dragon.log` first.
