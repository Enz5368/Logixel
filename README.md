# Logixel

Pour tester la version de développement Windows, double-cliquer sur `Logixel.cmd` après compilation avec `./scripts/build.ps1 Release -Dev`. Le lanceur utilise les dépendances locales de `.deps`.

Importer ajoute les fichiers à la bibliothèque. Sélectionnez une vignette, ou plusieurs avec Ctrl, puis glissez vers la timeline. Le temps affiché pendant le geste indique le début du premier clip. Le bouton « + À la tête de lecture » ajoute la sélection à la position du curseur. Chaque occurrence, y compris le premier visuel, peut être déplacée ou retirée. Le double-clic coupe un visuel avec son audio lié. Le clic droit ouvre les réglages disponibles.

Une photo dure cinq secondes. Les PDF et présentations peuvent être importés en pages fixes. Le rendu animé des présentations utilise PowerPoint installé localement. Le lecteur de présentations utilise LibreOffice ou PowerPoint installé localement. Le bouton supérieur exporte le montage entier. Le bouton de la timeline exporte la sélection.

Pour construire le One Dir sur le poste de développement déjà préparé, exécutez `powershell -ExecutionPolicy Bypass -File .\scripts\package-onedir.ps1` depuis la racine du dépôt. Le script compile la version Release et assemble le lecteur photo et PDF avec ses dépendances.

Lancer `dist/Logixel-dev-win64/Logixel.exe` ou extraire entièrement le ZIP de développement. Importer une vidéo, lire ou sélectionner une image, choisir l’entrée avec I, la dernière image avec O, puis exporter la sélection en MP4. Voir [le guide utilisateur](packaging/README.txt).

## Reconstruction Windows x64

Prérequis de développement : Git, curl, tar, Python 3, CMake, Ninja, MinGW-w64 UCRT POSIX et pkgconf. Utiliser un chemin ASCII pour le SDK et les outils GNU. Sur la machine de développement, des alias de lecteurs permettent d’utiliser le dossier de projet dont le chemin contient un accent. Le dossier livré est relogeable.

```powershell
./scripts/bootstrap.ps1
./scripts/build-mlt.ps1
./scripts/build.ps1 Debug
./scripts/build.ps1 Release
./scripts/package-onedir.ps1
./scripts/test-onedir.ps1 ./dist/Logixel-dev-win64
tar -a -cf dist/Logixel-dev-win64.zip -C dist Logixel-dev-win64
```

Le moteur distribué comprend MLT 7.42.0 (avformat et core), Qt Quick 6.8.3 et FFmpeg n8.1.4-18-g22b33bc196 avec OpenH264. Le kit MinGW 13.1.0 fourni par Qt compile l’interface. Le compilateur UCRT WinLibs 15.2.0 compile MLT et fournit la DLL winpthread requise par ses modules. Garder ce dernier dans le PATH du terminal de packaging.

La recette ouvre le même composant QML et appelle les mêmes opérations d’import, de recherche, de découpe et d’export que les boutons. Elle utilise des images et un son synthétiques, vérifie le déplacement du curseur en lecture, compare l’aperçu aux images de début et de fin de l’export, puis mesure la position des deux signaux audio dans le MP4. Le dossier temporaire de recette contient les médias et les diagnostics.

Le [cahier des charges](docs/cahier-des-charges.md) rassemble le périmètre, les recettes et les limites de la version de développement. Le [plan de la V1](docs/implementation-plan.md) décrit les étapes suivantes. Les essais avec des rushes Apple originaux et des installations Windows vierges nécessitent ces environnements.
