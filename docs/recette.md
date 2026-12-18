# Recette Studio — 18 décembre 2026

Windows x64, MSYS2 UCRT64. Essais locaux avec médias synthétiques. Le PATH réduit à Windows pour les recettes de distribution exclut les outils du SDK, mais ce poste n’est pas une installation vierge.

| Test exécuté | Résultat et portée |
|---|---|
| test-onedir.ps1 | Réussi : MOV, lecture et découpe, MP4 vertical 1080 × 1920, 90 images H.264 + AAC ; comparaison PSNR début/fin ≥ 24 dB et deux impulsions à 0,5 et 2,5 s à une image près. |
| test-workspace.ps1 | Réussi : proxy 25 %, marqueur, verrou, historique, niveau 75 %, fondus 8/15 images, sauvegarde et relecture d’une récupération, ancien format simulé en retirant les champs récents, extrait 120 % / +2 demi-tons, déplacement groupé, WAV décodable stéréo 48 kHz. |
| Comparaison de rendu | SHA-256 des images décodées identique avec et sans proxy sur la séquence testée. Ne compare pas les métadonnées ni les flux audio. |
| test-ui.ps1 | Cinq scénarios Qt Test réussis en rendu logiciel hors écran : relocalisation, sons dont clic sur l’onde, dépôt depuis la bibliothèque, audio lié, interactions. |
| test-sounds.py | Réussi : cache, Unicode, doublons et fichiers invalides. |
| Inspection graphique | Fenêtre Qt capturée sous Windows : commandes de préécoute à l’étroit en largeur réduite ; passage sur deux rangées, contrôle visuel après correction. |

Mesure ponctuelle : 60 positionnements successifs en 312 ms sur une exécution de développement (source 640 × 360). Ce chiffre inclut les appels de recherche, pas une mesure de cadence d’affichage ou de gain avant/après.

## Reproduire depuis la racine
~~~powershell
.\scripts\test-onedir.ps1 .\dist\Logixel-Studio
.\scripts\test-workspace.ps1 .\dist\Logixel-Studio
.\.deps\venv\Scripts\python.exe scripts/test-sounds.py dist\Logixel-Studio\ffmpeg.exe
~~~

Après compilation Release -Dev, lancer scripts/test-ui.ps1 sur **une copie** du OneDir : le script y ajoute un exécutable de test, Qt6Test et la plateforme hors écran. Les scripts affichent les emplacements des fichiers de diagnostic.

## Limites et prochaine qualification
- Tester le ZIP extrait sur Windows sans SDK, plusieurs DPI, GPU et écrans, longues prises 4K à cadence variable, HDR iPhone, capture, transcription, détourage et présentations. Pas de garantie générale de synchronisation ou de stabilité.
- Récupération testée par écriture et réouverture, pas par coupure de courant. Pas de test exhaustif des raccourcis, conflits de pistes, du solo ou du mixage à l’écoute.
- Hauteur commune et non individuelle ; miniature représentative, pas une pellicule continue. Les sons indépendants ont leur propre état. Le verrou protège le montage, pas tous les réglages d’effets. L’historique ne couvre pas toutes les préférences, importations et relocalisations.
- Deux raccourcis configurables. Infobulles et icônes SVG non généralisées. Main.qml et Editor.cpp restent volumineux.
- Accélération de l’interface via Qt selon le poste ; pas de sélection automatique d’encodeur matériel. Profilage CPU/GPU/RAM à poursuivre ; certains effets restent synchrones. Pas de quota global du cache ni de nettoyage automatique des extraits persistants.
- Avant publication : vérifier les licences transitives, les sources correspondantes, les droits des sons et modèles et les conditions des codecs. Voir licensing.md.
