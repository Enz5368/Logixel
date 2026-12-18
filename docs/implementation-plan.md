> **Mise à jour Studio, décembre 2026.** Priorités Studio : 1. Intégrité projet et export ; 2. Interactions et sons ; 3. Cache, packaging et tests. Suite : qualification sur poste vierge, profilage 4K, historique et réglages par piste. Voir [recette et limites](recette.md).

# Logixel — plan d’implémentation Windows

## Point de départ au 13 décembre 2026

Le dossier de travail était vide à l’audit. Git ne détectait aucun dépôt et le dossier ne contenait aucun AGENTS.md. Outils disponibles dans le PATH : Git 2.54.0.windows.1, CMake 4.3.1, Ninja 1.13.2 et GCC 15.2.0 x86_64-w64-mingw32 (WinLibs UCRT). Une DLL SQLite accompagne WinLibs. Les commandes Qt, windeployqt, melt, ffmpeg et ffprobe ne sont pas dans le PATH. Aucun SDK correspondant identifié dans les emplacements et variables contrôlés. Aucun média de recette fourni.

## Premier jalon exécutable

Sur Windows x64, lancer Logixel depuis un dossier déplacé, ouvrir un MOV, voir l’image et entendre le son, choisir les points d’entrée et de sortie, exporter ce segment en MP4 H.264/AAC SDR et le relire. Le format cible de ce jalon est 1080p/30. Commencer avec un clip synthétique de dix secondes comportant un compteur visuel et des impulsions audio. Couper de la seconde 2 incluse à la seconde 5 exclue. Attendre 90 images, le bon premier et dernier compteur et un écart son/image inférieur ou égal à une image. Répéter avec un MOV vertical iPhone H.264 ou HEVC. Documenter séparément les résultats synthétiques et ceux observés sur appareil.

Compiler en Debug et Release avec une chaîne MinGW x64 unique et compatible avec la version de Qt choisie. Construire MLT et ses bibliothèques contre le même préfixe. Consigner versions, empreintes, options et sources. Tester d’abord l’ouverture par le producteur MLT avformat et l’encodage H.264 sur la machine cible. Le premier paquet porte une version de développement. Réserver Logixel-1.0.0-win64 à la recette complète.

## Architecture

L’interface originale Qt Quick envoie les gestes d’édition aux contrôleurs C++. Le document JSON versionné conserve les identifiants des sources, pistes et clips, les points de coupe, la cadence rationnelle et les paramètres d’effets. Les commandes réversibles modifient ce modèle. Le constructeur de séquence en dérive le même graphe MLT pour la lecture et pour l’export hors ligne, avec des consommateurs distincts. Un travailleur assure le décodage et la livraison bornée des images au lecteur. Les opérations longues remontent progression, annulation et erreurs au contrôleur.

Conserver les timestamps source et leur base de temps. Pour les sources à cadence variable, garder la correspondance entre temps source et images du proxy à cadence fixe. Appliquer la rotation une seule fois. L’export repart des originaux. SQLite indexe les miniatures et proxies reconstruisibles. Les projets sont écrits atomiquement et restent indépendants du cache.

## Ordre de livraison

| Étape | Fonction livrée | Preuve exigée |
|---|---|---|
| 1. Coupe de bout en bout | Fenêtre sombre à quatre panneaux, import, lecture avec son, coupe et export du premier jalon | Test des 90 images et lancement du One Dir extrait sur Windows sans SDK |
| 2. Projet et bibliothèque | JSON versionné, sauvegarde automatique, récupération, relocalisation, miniatures, cache et proxies | Rouvrir un montage après déplacement du média et reconstruire le cache |
| 3. Montage multipiste | Commandes de pistes, déplacer, scinder, rogner, suppression avec raccord, magnétisme, formes d’onde, marqueurs et historique | Vérifier les bornes, le mixage et les opérations annuler/rétablir sur deux pistes vidéo et deux audio |
| 4. Composition | Inspecteur, transformations, images clés, textes, SRT, transitions, LUT et effets | Comparer des images de référence du lecteur et du fichier exporté aux mêmes instants |
| 5. iPhone et exports | Qualification complète des entrées Apple, gestion des couleurs, profils H.264 SDR, HEVC, HEVC HDR et ProRes, WebM et audio seul | Relire les exports sur appareil, mesurer synchro et orientation, vérifier profondeur et métadonnées |
| 6. Diffusion | Optimisation, traitement des erreurs, ZIP One Dir, licences, instructions | Extraire sur Windows 10 et 11 x64 propres, hors ligne, sans codec ajouté et sans PATH de développement, puis exécuter le parcours complet |

## Recette iPhone et robustesse

- H.264 SDR 1080p/30 et 4K/60, HEVC 8 et 10 bits, MOV/MP4/M4V et ProRes. Vérifier décodage, recherche, durée, son et orientation. Inclure AAC, ALAC et PCM en conteneurs appropriés.
- VFR, ralenti et 4K/120 si un fichier est disponible. Tester la correspondance image/temps en début et fin de montage après génération de proxy. Distinguer capture haute cadence et plage de ralenti éditée sur téléphone.
- HDR10, HLG et Dolby Vision. Identifier le profil d’entrée, vérifier le rendu SDR sur mire et qualifier la chaîne 10 bits jusqu’à l’export HDR. Un décodage de la couche de base ne valide pas la restitution Dolby Vision.
- HEIC/HEIF pivoté, JPEG, PNG, DNG/ProRAW et Live Photo. Vérifier le décodage pleine définition du DNG et associer photo et MOV par identifiant de contenu quand disponible.
- Projet de 30 minutes, pistes superposées, média absent, reprise après interruption, export annulé et destination non inscriptible. Conserver intacte toute sortie préexistante en cas d’échec.
- Tests synthétiques reproductibles avec provenance. Les rushes personnels de validation restent hors dépôt. Indiquer « non vérifié » si un appareil, un profil ou un média manque.

## Fichiers du premier jalon

Documents de cadrage créés : docs/implementation-plan.md et docs/licensing.md. Fichiers prévus à l’implémentation :

```text
.gitignore
CMakeLists.txt
CMakePresets.json
README.md
LICENSES.md
cmake/FindMLT.cmake
third_party/dependencies.lock.json
src/app/main.cpp
src/app/EditorController.h
src/app/EditorController.cpp
src/timeline/ClipRange.h
src/timeline/ClipRange.cpp
src/playback/MltSession.h
src/playback/MltSession.cpp
src/playback/PreviewItem.h
src/playback/PreviewItem.cpp
src/export/ExportJob.h
src/export/ExportJob.cpp
ui/MainWindow.qml
tests/unit/ClipRangeTest.cpp
tests/integration/SegmentExportTest.cpp
tests/fixtures/generate.ps1
tests/fixtures/README.md
scripts/bootstrap.ps1
scripts/build.ps1
scripts/test.ps1
scripts/package-onedir.ps1
packaging/windows/qt.conf
packaging/windows/README.txt
docs/release-checklist.md
```

Le script de packaging utilisera windeployqt avec analyse des imports QML, puis ajoutera le runtime du compilateur, les DLL et données MLT, les codecs, les profils et les notices à partir du manifeste verrouillé. Les chemins de chargement seront relatifs à Logixel.exe. Vérifier les modules chargés dynamiquement en exécutant le test de coupe depuis le paquet extrait.
