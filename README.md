# Logixel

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

Le [plan de la V1](docs/implementation-plan.md) décrit les étapes suivantes. Les essais avec des rushes Apple originaux et des installations Windows vierges nécessitent ces environnements.
