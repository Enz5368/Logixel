# Logixel — configuration de distribution proposée

## Paquet de développement 0.1

Le paquet Windows x64 inclut les DLL de Qt 6.12.1 (Qt Base, Declarative, SVG), le runtime MinGW 16.2.0 de MSYS2 UCRT64, MLT 7.42.0 (API C, core et avformat), libiconv 1.19.1, dlfcn-win32 1.4.2 et les bibliothèques FFmpeg n8.1.4-18-g22b33bc196. Les paramètres du moteur figurent dans `scripts/build-mlt.ps1`. Les fichiers SPDX de Qt et les options FFmpeg sont copiés sous `licenses/` avec les notices. Le script de bootstrap référence le build daté du 13 décembre 2026. Le SHA-256 attendu figure dans bootstrap.ps1. Les avis des bibliothèques Python, de Whisper, de whisper.cpp, de rembg et du dépôt U-2-Net accompagnent le paquet. Vérifier séparément la provenance et les droits des sons et des poids des modèles.

Le build FFmpeg active la version 3 de la LGPL et OpenH264. La commande d’export utilise le codeur logiciel libopenh264, puis AAC s’il existe une piste son. Le paquet n’active ni --enable-gpl ni --enable-nonfree. Préparer les sources correspondantes des composants et vérifier les notices de toutes les dépendances transitives et les conditions applicables aux codecs avant diffusion publique.

## Options étudiées pour la V1

| Composant | Usage et mode proposé | Contrôle pour le One Dir |
|---|---|---|
| Qt 6 Core, Gui, Qml, Quick, Quick Controls, Qt Test pour les tests | DLL, sélection de modules disponibles sous LGPLv3 ou licence commerciale applicable | Vérifier chaque module et plugin, notices tierces et conditions de remplacement. Qualifier une version compatible Windows 10 et 11 x64. |
| MLT et MLT++ | Cœur LGPL 2.1, liaison dynamique, modules sélectionnés pour la lecture et l’export | Examiner core, avformat et la sortie audio retenue. Exclure les modules GPL du profil proposé. Inventorier DLL et données de chaque service effectivement chargé. |
| FFmpeg et ffprobe | Bibliothèques partagées, outil ffprobe pour diagnostic et recette | Base candidate : --enable-shared --disable-static --disable-gpl --disable-nonfree --disable-autodetect puis activer explicitement les dépendances nécessaires, dont Media Foundation pour le test d’export. Capturer la configuration, les décodeurs, filtres et encodeurs réellement construits. |
| libheif et décodeur HEVC | DLL optionnelles pour les images HEIC si les tests FFmpeg l’exigent. libheif est sous LGPL. | Vérifier séparément le décodeur et les plugins chargés. Préférer un build limité au décodage requis. |
| SQLite | Cache local via Qt SQL et son plugin SQLite, à partir du deuxième jalon | SQLite amont est dans le domaine public. Inventorier la version, le plugin Qt et le mode de construction effectif. |
| Runtime MinGW-w64 | Bibliothèques de support du binaire x64 | Relever les fichiers réellement chargés, leur provenance et leurs notices. |

Pour H.264, tester h264_mf avec un encodage réel sur les configurations Windows cibles, y compris sans GPU dédié. Pour HEVC, sonder également l’encodeur avant d’afficher le profil. Le décodage des MOV iPhone doit fonctionner via les DLL fournies. Une machine dépourvue d’encodeur système opérationnel échoue au critère H.264 obligatoire si aucun encodeur redistribuable de repli n’est retenu. Cette décision doit précéder la promesse de compatibilité universelle.

Un FFmpeg construit avec libx264 ou libx265 sous GPL relève d’une configuration GPL distincte, qui nécessite une revue de l’intégration avant distribution. Exclure --enable-nonfree de toute distribution. Documenter les sources correspondantes, modifications, instructions de reconstruction et notices des bibliothèques livrées. Faire valider les obligations liées aux brevets H.264, HEVC et AAC ainsi que les conditions spécifiques à Dolby Vision pour les marchés visés.

Références : [FFmpeg, licences](https://ffmpeg.org/legal.html), [encodeurs Media Foundation](https://ffmpeg.org/ffmpeg-codecs.html#MediaFoundation), [licences MLT](https://mltframework.org/docs/copyrightpolicy/), [modules MLT](https://mltframework.org/docs/install/), [licences Qt](https://doc.qt.io/qt-6/licensing.html), [déploiement Windows](https://doc.qt.io/qt-6/windows-deployment.html), [libheif](https://github.com/strukturag/libheif), [SQLite](https://sqlite.org/copyright.html).
