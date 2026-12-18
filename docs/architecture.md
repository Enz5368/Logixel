# Installation et architecture Windows x64

## Reconstruire
Depuis PowerShell à la racine (Git, Python 3.11 x64 avec venv/pip, tar Windows, accès réseau, winget si MSYS2 manque) :

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\one.ps1
~~~

Le nom horodaté sous dist évite d’écraser une version. Pour un autre nom, ajouter par exemple -Name Logixel-Essai. Ne pas réutiliser un nom existant. Prévoir plusieurs Go libres et fermer les autres sessions MSYS2 si une mise à jour est nécessaire.

1. one.ps1 recherche MSYS2 dans C:\msys64, installe si nécessaire le kit UCRT64 (GCC, Qt6, Ninja, CMake, pkgconf). Référence testée : Qt 6.12.1, GCC 16.2.0. Les paquets MSYS2 évoluent.
2. bootstrap.ps1 prépare .deps, le venv Python, MLT 7.42.0 et FFmpeg partagé 8.1. Les téléchargements curl utilisent les autorités natives. FFmpeg et les téléchargements de transcription/détourage sont vérifiés par SHA-256. En réseau filtré, utiliser le certificat racine approuvé par le service informatique et un index Python proposant les versions demandées (PIP_CERT et PIP_INDEX_URL pour le processus). Ne pas désactiver TLS.
3. build-mlt.ps1 construit core et avformat. package-onedir.ps1 compile le C++ et le QML, construit le lecteur auxiliaire PyInstaller, réunit ressources, modèles et licences. windeployqt déploie Qt ; runtime.py complète les imports PE résolus dans UCRT64.
4. Les deux recettes du paquet doivent réussir avant compression. La dernière commande affiche le SHA-256. En cas d’échec, consulter la première erreur et conserver le répertoire de diagnostic indiqué.

Pour développer après préparation :

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\build.ps1 Release -Dev
.\Logixel.cmd
~~~

## Flux de données
- main.cpp initialise Qt, MLT et le contexte QML. Main.qml orchestre les gestes ; SoundShelf.qml gère la préécoute ; Preferences.qml stocke les choix locaux. Le modèle Editor reste l’autorité sur les clips.
- Editor.cpp : import, lecture, placement à l’image, historique et rendu. Workspace.cpp : politique de piste, marqueurs, récupération et génération asynchrone d’extraits. Effects.cpp : traitements visuels. Les travaux externes passent par QProcess ; l’aperçu conserve du calcul synchrone.
- Project.cpp sérialise en JSON v1 par QSaveFile. Les champs tracks, markers et fadeOut sont facultatifs. Sans fadeOut, le fondu historique sert aux deux extrémités. L’historique en mémoire n’est pas une sauvegarde.
- Les vignettes et enveloppes sont réutilisables par chemin, taille et date. Les copies légères ne remplacent pas le chemin vidéo de rendu. Distinguer cache temporaire, projets, médias et fichiers Samples persistants. Le diagnostic local diagnostic.log peut contenir des chemins privés : le relire avant partage.
- scripts/import-visual.py est figé dans media-reader. Les conversions de présentations dépendent toujours des logiciels bureautiques installés.
