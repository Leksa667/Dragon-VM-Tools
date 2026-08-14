#pragma once
#include "core.hpp"
#include <string>

namespace dvm {

#define DVM_STRINGS(X)                                                                 \
  X(AppTagline, L"Machines de test jetables", L"Disposable test machines")             \
  X(Navigation, L"NAVIGATION", L"NAVIGATION")                                          \
  X(NavMachines, L"Machines", L"Machines")                                             \
  X(NavSession, L"Session", L"Session")                                                \
  X(NavDiagnostics, L"Diagnostic", L"Diagnostics")                                     \
  X(Journal, L"Journal", L"Log file")                                                  \
  X(Status, L"ÉTAT", L"STATUS")                                                        \
  X(Locations, L"EMPLACEMENTS", L"LOCATIONS")                                          \
  X(Ready, L"Prêt", L"Ready")                                                          \
  X(Language, L"Langue", L"Language")                                                  \
                                                                                       \
  X(MachinesSubtitle,                                                                  \
    L"Modèles enregistrés. Un clone jetable est créé au lancement.",                    \
    L"Registered templates. A disposable clone is created on launch.")                  \
  X(SessionSubtitle,                                                                   \
    L"Cycle de vie du clone temporaire et transfert de fichiers.",                      \
    L"Temporary clone lifecycle and file transfer.")                                    \
  X(DiagnosticsSubtitle,                                                               \
    L"Détection des moteurs et emplacements gérés par l'application.",                  \
    L"Engine detection and application-managed locations.")                             \
                                                                                       \
  X(Refresh, L"Actualiser", L"Refresh")                                                \
  X(Import, L"Importer", L"Import")                                                    \
  X(Create, L"Créer", L"Create")                                                       \
  X(Detect, L"Détecter", L"Detect")                                                    \
  X(LaunchSession, L"Lancer la session", L"Start session")                             \
  X(OpenExchange, L"Ouvrir Exchange", L"Open Exchange")                                \
  X(Stop, L"Arrêter", L"Stop")                                                         \
  X(Clean, L"Nettoyer", L"Clean up")                                                   \
  X(DataFolder, L"Dossier de données", L"Data folder")                                 \
  X(RunTestAgain, L"Relancer le test", L"Run detection again")                         \
  X(SeeMachines, L"Voir les machines", L"Go to machines")                              \
  X(Cancel, L"Annuler", L"Cancel")                                                     \
  X(Browse, L"Parcourir…", L"Browse…")                                                 \
  X(Edit, L"Modifier", L"Edit")                                                        \
                                                                                       \
  X(StateCreating, L"Création", L"Creating")                                           \
  X(StateRunning, L"En cours", L"Running")                                             \
  X(StateStopped, L"Arrêtée", L"Stopped")                                              \
  X(StateKept, L"Conservée", L"Kept")                                                  \
  X(StateFailed, L"Échec", L"Failed")                                                  \
  X(BadgeRunning, L"EN COURS", L"RUNNING")                                             \
  X(BadgeDetected, L"DÉTECTÉ", L"DETECTED")                                            \
  X(BadgeMissing, L"ABSENT", L"MISSING")                                               \
  X(Install, L"Installer", L"Install")                                                 \
  X(OfficialSite, L"Site officiel", L"Official site")                                  \
  X(StepInstalling, L"Installation du moteur…", L"Installing the engine…")             \
  X(ToastInstalled, L"Moteur installé : ", L"Engine installed: ")                      \
  X(ErrInstall, L"Installation impossible", L"Installation failed")                    \
  X(ErrNoSilentInstall,                                                                \
    L"Ce moteur ne peut pas être installé automatiquement : ouvrez le site "           \
    L"officiel.",                                                                       \
    L"This engine cannot be installed automatically: open the official site.")          \
                                                                                       \
  X(NoSession, L"Aucune session", L"No session")                                       \
  X(HostIntact,                                                                        \
    L"Le poste hôte reste intact tant qu'aucun clone n'est lancé.",                     \
    L"The host stays untouched until a clone is started.")                              \
  X(ActiveClone, L"Clone temporaire actif", L"Temporary clone active")                 \
  X(NoCloneCreated,                                                                    \
    L"Aucun clone créé - nettoyez la session",                                          \
    L"No clone created - clean up the session")                                         \
  X(HintLdCopy,                                                                        \
    L" Vérifiez que l'instance source existe et qu'elle est éteinte, et que le nom "    \
    L"reste court.",                                                                    \
    L" Check that the source instance exists, is powered off, and that the name "      \
    L"stays short.")                                                                    \
  X(EmptyMachinesTitle, L"Aucune machine enregistrée", L"No machine registered")       \
  X(EmptyMachinesBody,                                                                 \
    L"Importez un .vmx, un .vbox ou une instance LDPlayer, détectez les machines "     \
    L"déjà installées, ou créez-en une depuis une image ISO. La machine maître "        \
    L"n'est jamais modifiée.",                                                          \
    L"Import a .vmx, a .vbox or an LDPlayer instance, detect machines already "        \
    L"installed, or create one from an ISO image. The master machine is never "        \
    L"modified.")                                                                       \
  X(EmptySessionTitle, L"Aucune session active", L"No active session")                 \
  X(EmptySessionBody,                                                                  \
    L"Sélectionnez une machine puis lancez-la. Le clone lié, son dossier "             \
    L"d'échange et son manifeste sont créés pour vous.",                                \
    L"Select a machine and start it. The linked clone, its exchange folder and "       \
    L"its manifest are created for you.")                                               \
                                                                                       \
  X(FieldId, L"IDENTIFIANT", L"IDENTIFIER")                                            \
  X(FieldClone, L"CLONE", L"CLONE")                                                    \
  X(FieldExchange, L"ÉCHANGE", L"EXCHANGE")                                            \
  X(FieldMode, L"MODE", L"MODE")                                                       \
  X(ModeClone, L"Clone lié", L"Linked clone")                                          \
  X(ModeSnapshot, L"Snapshot", L"Snapshot")                                            \
  X(TemplateMissing, L"Modèle introuvable", L"Template not found")                     \
  X(RootLabel, L"Racine", L"Root")                                                     \
  X(SessionsLabel, L"Sessions", L"Sessions")                                           \
                                                                                       \
  X(DropHere, L"Déposez vos fichiers ici", L"Drop your files here")                    \
  X(DropHintShared,                                                                    \
    L"Les fichiers sont copiés dans Exchange, monté dans la machine sous le nom "      \
    L"DragonDrop.",                                                                     \
    L"Files are copied into Exchange, mounted inside the machine as DragonDrop.")      \
  X(DropHintAndroid,                                                                   \
    L"Les fichiers sont copiés dans Exchange puis poussés vers "                        \
    L"/sdcard/Download/DragonDrop.",                                                    \
    L"Files are copied into Exchange then pushed to /sdcard/Download/DragonDrop.")     \
                                                                                       \
  X(StepPreparing, L"Préparation…", L"Preparing…")                                     \
  X(StepChecking, L"Vérification des prérequis…", L"Checking prerequisites…")          \
  X(StepCloning, L"Création du clone lié…", L"Creating the linked clone…")             \
  X(StepReverting, L"Retour au snapshot…", L"Restoring the snapshot…")                 \
  X(StepStarting, L"Démarrage de la machine…", L"Starting the machine…")               \
  X(StepWaitingBoot, L"Attente du démarrage d'Android…", L"Waiting for Android to boot…") \
  X(StepUnlocking, L"Retrait du verrouillage d'écran…", L"Removing the screen lock…")  \
  X(StepStopping, L"Arrêt en cours…", L"Stopping…")                                    \
  X(StepDeleting, L"Suppression du clone temporaire…", L"Deleting the clone…")         \
  X(StepCopying, L"Copie des fichiers…", L"Copying files…")                            \
  X(StepScanning, L"Recherche des machines installées…", L"Scanning installed VMs…")   \
  X(StepCreating, L"Création de la machine…", L"Creating the machine…")                \
                                                                                       \
  X(ToastRefreshed, L"État actualisé.", L"State refreshed.")                           \
  X(ToastImported, L"Modèle importé : ", L"Template imported: ")                       \
  X(ToastRemoved,                                                                       \
    L"Modèle retiré. Aucun fichier de machine n'a été supprimé.",                       \
    L"Template removed. No machine file was deleted.")                                  \
  X(ToastSessionReady,                                                                 \
    L"Session active - déposez vos fichiers.",                                          \
    L"Session active - drop your files.")                                               \
  X(ToastSessionStopped,                                                               \
    L"Session arrêtée. Conservez-la ou nettoyez-la.",                                   \
    L"Session stopped. Keep it or clean it up.")                                        \
  X(ToastSessionCleaned, L"Session temporaire supprimée.", L"Temporary session removed.") \
  X(ToastCreated, L"Machine créée : ", L"Machine created: ")                           \
  X(ToastBusy,                                                                          \
    L"Opération en cours - patientez avant de quitter.",                                \
    L"Operation running - wait before closing.")                                        \
  X(ToastSessionExists,                                                                \
    L"Une session existe déjà. Nettoyez-la avant d'en lancer une autre.",               \
    L"A session already exists. Clean it up before starting another one.")              \
  X(ToastDropWithoutSession,                                                           \
    L"Lancez une session avant de déposer des fichiers.",                               \
    L"Start a session before dropping files.")                                          \
  X(ToastRemoveDuringSession,                                                          \
    L"Impossible de retirer un modèle pendant une session.",                            \
    L"A template cannot be removed while a session is running.")                        \
  X(ToastBadFormat,                                                                    \
    L"Formats acceptés : .vmx, .vbox ou l'exécutable LDPlayer.",                        \
    L"Accepted formats: .vmx, .vbox or the LDPlayer executable.")                       \
  X(ToastNothingFound,                                                                 \
    L"Aucune machine supplémentaire détectée.",                                         \
    L"No additional machine detected.")                                                 \
  X(ToastFoundOne, L" machine ajoutée.", L" machine added.")                           \
  X(ToastFoundMany, L" machines ajoutées.", L" machines added.")                       \
  X(ToastCopiedSuffix, L" élément(s) copié(s) dans DragonDrop", L" item(s) copied to DragonDrop") \
  X(ToastFailedSuffix, L" en erreur.", L" failed.")                                    \
  X(ToastUnknownProvider,                                                              \
    L"Moteur de cette session inconnu : impossible d'agir dessus. Utilisez le "        \
    L"dossier de données pour la retirer manuellement.",                                \
    L"Unknown engine for this session: no action possible. Use the data folder to "    \
    L"remove it manually.")                                                             \
  X(ToastNameRequired, L"Donnez un nom à la machine.", L"Give the machine a name.")    \
  X(ToastNameInvalid,                                                                  \
    L"Le nom contient un caractère interdit.",                                          \
    L"The name contains a forbidden character.")                                        \
  X(ToastNameTaken, L"Ce nom est déjà utilisé.", L"That name is already used.")        \
                                                                                       \
  X(ConfirmRemoveTitle, L"Retirer le modèle", L"Remove template")                      \
  X(ConfirmRemoveBody,                                                                 \
    L" » du lanceur ?\nLa machine maître ne sera pas supprimée.",                       \
    L" » from the launcher?\nThe master machine will not be deleted.")                  \
  X(ConfirmRemoveLead, L"Retirer « ", L"Remove « ")                                    \
  X(ConfirmCleanTitle, L"Nettoyage sûr", L"Safe cleanup")                              \
  X(ConfirmCleanBody,                                                                  \
    L"Supprimer définitivement le clone temporaire et son dossier d'échange ?",        \
    L"Permanently delete the temporary clone and its exchange folder?")                 \
                                                                                       \
  X(CreateTitle, L"Créer une machine", L"Create a machine")                            \
  X(CreateEngine, L"Moteur", L"Engine")                                                \
  X(CreateName, L"Nom", L"Name")                                                       \
  X(CreateOs, L"Système", L"Guest OS")                                                 \
  X(CreateCpu, L"Processeurs", L"vCPU")                                                \
  X(CreateRam, L"Mémoire (Mo)", L"Memory (MB)")                                        \
  X(CreateDisk, L"Disque (Go)", L"Disk (GB)")                                          \
  X(CreateIso, L"Image ISO", L"ISO image")                                             \
  X(CreateOffline, L"Démarrer sans réseau", L"Start without network")                  \
  X(CreateNoIso, L"Aucune image sélectionnée", L"No image selected")                   \
  X(SearchPlaceholder, L"Filtrer les machines…", L"Filter machines…")                  \
                                                                                       \
  X(ErrVmwareMissing, L"VMware Workstation n'est pas installé.",                       \
    L"VMware Workstation is not installed.")                                            \
  X(ErrVboxMissing, L"VirtualBox n'est pas installé.", L"VirtualBox is not installed.")\
  X(ErrLdMissing, L"LDPlayer n'est pas installé.", L"LDPlayer is not installed.")      \
  X(ErrVmxInvalid, L"Fichier .vmx introuvable ou invalide : ",                          \
    L"Missing or invalid .vmx file: ")                                                  \
  X(ErrVboxInvalid, L"Fichier .vbox introuvable ou invalide : ",                        \
    L"Missing or invalid .vbox file: ")                                                 \
  X(ErrLdInstance, L"Indiquez le nom ou l'index de l'instance LDPlayer.",              \
    L"Provide the LDPlayer instance name or index.")                                    \
  X(ErrUnsafePath, L"Chemin de session non sûr.", L"Unsafe session path.")             \
  X(ErrNoCreate, L"Ce moteur ne sait pas créer de machine.",                            \
    L"This engine cannot create a machine.")                                            \
  X(ErrTimedOut, L" : délai dépassé, le moteur ne répond pas.",                         \
    L": timed out, the engine is not responding.")                                      \
  X(ErrCode, L" (code ", L" (code ")                                                   \
  X(ErrCloneVmware, L"Échec du clone VMware", L"VMware clone failed")                  \
  X(ErrCloneVbox, L"Échec du clone VirtualBox", L"VirtualBox clone failed")            \
  X(ErrCloneLd, L"Échec de la copie LDPlayer depuis l'instance ",                       \
    L"LDPlayer copy failed from instance ")                                             \
  X(ErrStartVmware, L"Échec du lancement VMware", L"VMware start failed")              \
  X(ErrStartVbox, L"Échec du lancement VirtualBox", L"VirtualBox start failed")        \
  X(ErrStartLd, L"Échec du lancement LDPlayer", L"LDPlayer start failed")              \
  X(ErrStopVmware, L"Échec de l'arrêt VMware", L"VMware stop failed")                  \
  X(ErrStopVbox, L"Échec de l'arrêt VirtualBox", L"VirtualBox stop failed")            \
  X(ErrStopLd, L"Échec de l'arrêt LDPlayer", L"LDPlayer stop failed")                  \
  X(ErrDeleteVbox, L"VirtualBox n'a pas pu supprimer le clone",                        \
    L"VirtualBox could not delete the clone")                                           \
  X(ErrDeleteLd, L"LDPlayer n'a pas pu supprimer le clone",                            \
    L"LDPlayer could not delete the clone")                                             \
  X(ErrRevertVmware, L"Retour au snapshot VMware impossible",                          \
    L"VMware snapshot revert failed")                                                   \
  X(ErrRevertVbox, L"Restauration du snapshot VirtualBox impossible",                  \
    L"VirtualBox snapshot restore failed")                                              \
  X(ErrNoSnapshotVmware,                                                               \
    L"Le modèle VMware n'a pas de snapshot et il est impossible d'en créer un",        \
    L"The VMware template has no snapshot and none could be created")                   \
  X(ErrNoSnapshotVbox,                                                                 \
    L"Le modèle VirtualBox n'a pas de snapshot et il est impossible d'en créer un",    \
    L"The VirtualBox template has no snapshot and none could be created")               \
  X(ErrShareFailed,                                                                    \
    L"Clone créé, mais le dossier Exchange n'a pas pu être monté.",                     \
    L"Clone created, but the Exchange folder could not be mounted.")                    \
  X(ErrPushAndroid,                                                                    \
    L"Copié dans Exchange, mais transfert Android impossible",                          \
    L"Copied to Exchange, but the Android transfer failed")                             \
  X(ErrDiskCreate, L"Création du disque virtuel impossible",                            \
    L"Virtual disk creation failed")                                                    \
  X(ErrDiskAttach, L"Rattachement du disque impossible", L"Disk attachment failed")    \
  X(ErrCreateVbox, L"Création VirtualBox impossible", L"VirtualBox creation failed")   \
  X(ErrCreateLd, L"Création de l'instance LDPlayer impossible",                         \
    L"LDPlayer instance creation failed")                                               \
  X(ErrVdiskMissing, L"vmware-vdiskmanager.exe introuvable à côté de vmrun.",          \
    L"vmware-vdiskmanager.exe not found next to vmrun.")                                \
  X(ErrFolderCreate, L"Impossible de créer le dossier de la machine.",                  \
    L"The machine folder could not be created.")                                        \
  X(ErrVmxUnreadable, L"Fichier .vmx illisible : ", L"Unreadable .vmx file: ")       \
  X(ErrWrite, L"Écriture impossible : ", L"Cannot write: ")                           \
  X(ErrWriteCut, L"Écriture interrompue : ", L"Write interrupted: ")                  \
  X(ErrAtomicReplace, L"Remplacement atomique refusé (erreur ",                        \
    L"Atomic replace refused (error ")                                                 \
  X(ErrSessionPath, L"Chemin de session refusé.", L"Session path refused.")           \
  X(ErrSessionDir, L"Répertoire de session impossible à créer.",                       \
    L"The session directory could not be created.")                                    \
  X(ErrManifest, L"Manifeste de session impossible à écrire.",                         \
    L"The session manifest could not be written.")                                     \
  X(ErrDeleteRefused,                                                                  \
    L"Refus de supprimer un chemin non géré ou un manifeste incohérent.",              \
    L"Refusing to delete an unmanaged path or an inconsistent manifest.")               \
  X(ErrSessionRemove, L"Suppression du dossier de session refusée : ",                 \
    L"Session folder deletion refused: ")                                               \
  X(ErrPointerRemove,                                                                  \
    L"Clone supprimé, mais pointeur de session impossible à retirer.",                  \
    L"Clone deleted, but the session pointer could not be removed.")                    \
  X(ErrDirect2D, L"Direct2D indisponible sur ce système.",                              \
    L"Direct2D is unavailable on this system.")                                         \
  X(CliAlreadyInstalled, L" est déjà installé.", L" is already installed.")            \
  X(CliInstalled, L"Installé : ", L"Installed: ")                                      \
  X(CliUnknownEngine, L"Moteur inconnu : vmware | vbox | ldplayer",                     \
    L"Unknown engine: vmware | vbox | ldplayer")                                        \
  X(CliOfficialSite, L"Site officiel : ", L"Official site: ")                          \
  X(CliNoActiveSession, L"Aucune session active.", L"No active session.")              \
  X(CliNoSession, L"Aucune session.", L"No session.")                                  \
  X(CliSessionStarted, L"Session lancée : ", L"Session started: ")                     \
  X(CliTemplateImported, L"Modèle importé : ", L"Template imported: ")                 \
  X(CliMachineCreated, L"Machine créée : ", L"Machine created: ")                      \
  X(CliSessionExists, L"Une session existe déjà. Utilisez cleanup.",                    \
    L"A session already exists. Use cleanup.")                                          \
  X(CliTemplateNotFound, L"Modèle introuvable.", L"Template not found.")               \
  X(CliFileNotFound, L"Fichier à transférer introuvable.",                              \
    L"The file to transfer was not found.")                                             \
  X(CliCopyFailed, L"Copie vers Exchange impossible.", L"Copy to Exchange failed.")    \
  X(CliNameRequired, L"--name est obligatoire.", L"--name is required.")               \
  X(OfficialImages, L"Images officielles", L"Official images")                        \
  X(DownloadImage, L"Télécharger", L"Download")                                       \
  X(StepResolving, L"Recherche de la dernière version…", L"Looking up the latest release…") \
  X(StepDownloading, L"Téléchargement de l'image…", L"Downloading the image…")        \
  X(StepVerifying, L"Vérification de l'empreinte SHA-256…", L"Verifying the SHA-256 checksum…") \
  X(ToastImageReady, L"Image vérifiée et prête : ", L"Image verified and ready: ")    \
  X(ToastImageAlready, L"Image déjà téléchargée : ", L"Image already downloaded: ")   \
  X(ToastCancelled, L"Téléchargement annulé.", L"Download cancelled.")                \
  X(ErrNetwork, L"Erreur réseau ", L"Network error ")                                 \
  X(ErrBadUrl, L"Adresse invalide.", L"Invalid address.")                             \
  X(ErrHttpStatus, L"Le serveur a répondu ", L"The server answered ")                 \
  X(ErrIncomplete, L"Téléchargement incomplet.", L"Incomplete download.")             \
  X(ErrNoImageFound, L"Aucune image trouvée dans la liste officielle.",                \
    L"No image found in the official list.")                                           \
  X(ErrNoDirectDownload,                                                               \
    L"Microsoft ne publie pas de lien direct : la page officielle s'ouvre.",           \
    L"Microsoft publishes no direct link: the official page opens.")                    \
  X(ToastNoChecksum,                                                                   \
    L" (Microsoft ne publie pas d'empreinte pour cette image)",                          \
    L" (Microsoft publishes no checksum for this image)")                                \
  X(ErrChecksum,                                                                        \
    L"Empreinte SHA-256 incorrecte, fichier supprimé. Réessayez.",                      \
    L"SHA-256 checksum mismatch, file deleted. Try again.")                             \
  X(CliBadImport,                                                                       \
    L"Fichier .vmx ou .vbox invalide. Pour LDPlayer, ajoutez --provider ldplayer.",     \
    L"Invalid .vmx or .vbox file. For LDPlayer, add --provider ldplayer.")

enum Str {
#define DVM_ENUM(name, fr, en) S_##name,
  DVM_STRINGS(DVM_ENUM)
#undef DVM_ENUM
      S_Count
};

void set_language(Language value);
Language language();
const wchar_t *tr(Str id);
inline std::wstring trs(Str id) { return tr(id); }

} // namespace dvm
