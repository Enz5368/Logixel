> **Mise à jour Studio, décembre 2026.** Pour la préécoute interactive, les catégories et les extraits traités, voir le [guide](guide.md). Voir [recette et limites](recette.md).

# Logixel — Effets et sons

## Utiliser le montage

1. Dans **Effets → Sons et bruitages**, chercher un son et l’écouter avec ▶. La barre du bas commande la préécoute. Le menu ⋯ active l’écoute au survol, la grille ou le dossier personnel. Le dossier personnel est référencé, ses fichiers restent sur place.
2. Glisser le nom ou la forme d’onde dans le montage, ou cliquer sur + à la tête de lecture. Le clic droit sur le clip audio propose de répéter le son. Les répétitions sont des clips indépendants.
3. Déposer un effet sur son clip cible. Le + utilise la sélection si elle recouvre le curseur. Sans cible, un effet audio agit sur le mix et un effet visuel sur une piste. Vérifier la destination à droite. Les pistes inférieures sont traitées source par source avant composition.
4. Cliquer sur un bloc pour ouvrir ses propriétés. Tirer ses bords, le déplacer ou double-cliquer pour le scinder. Le bouton Fixer protège le déplacement et la coupe à la souris. Les flèches changent l’ordre des traitements.
5. Pour faire apparaître et disparaître un flou, créer un bloc de cinq secondes, puis placer des losanges aux images 0, 30, 120 et 149 avec les intensités 0, 80, 80 et 0. Le dernier instant inclus est 149 à 30 i/s. Les valeurs sont interpolées. Cliquer sur un temps pour le rejoindre ou le maintenir pour déplacer la clé au curseur.
6. Sur un effet visuel compatible, choisir ellipse ou rectangle et faire glisser le masque ou sa poignée. Pour le suivi, sélectionner une zone contrastée sur la première image du bloc attaché à une vidéo. Le suivi du visage cherche le plus grand visage frontal au départ. Vérifier les résultats sur toute la durée, y compris si aucune perte n’est signalée. Le suivi par corrélation peut dériver. Reprendre manuellement les positions après une perte.
7. Sous **Effets → Transitions**, déposer une transition à la jonction de deux clips contigus. Le fondu enchaîné et le balayage ont besoin d’images disponibles avant le point d’entrée du second clip vidéo. La transition utilise ces images et superpose les clips sans décaler leur fin. Annuler l’opération entière avec Ctrl+Z pour retirer aussi ce chevauchement.
8. Sélectionner un média puis **Traiter une copie** pour créer un WAV ou MP4 et l’ajouter à la bibliothèque. Cette opération traite la source entière. Une suppression de silences sur le WAV modifie sa durée sans couper la vidéo associée. La lecture inversée de longues sources peut demander beaucoup de mémoire.

## Catalogue local

Le démarrage lance le lecteur auxiliaire en arrière-plan. Le catalogue analyse le contenu audio avec FFprobe et FFmpeg, déduplique par SHA-256 et mémorise les métadonnées et les enveloppes en cache utilisateur. La durée et les crêtes proviennent du décodage mono à 8 kHz. La classification utilise les noms, sans classification sémantique du signal. Une origine sur disque ne vaut pas autorisation de redistribution. Les 21 MP3 restent locaux.

| Groupe | Sons identifiés |
| --- | --- |
| Réactions et rires (6) | Fou rire mexicain, Rire 01, Oh !, Ouh !, Wow !, OK |
| Jeux et Internet (3) | Game Over, Saut de Mario, Intro Brazzers |
| Musiques (5) | Divine, dramatique, gangster, inquiétante, théorie du complot |
| Bruitages et transitions (3) | Flashback, coup de feu, jingle SNCF |
| Répliques et humour (4) | J’ai autre chose à faire, Je préfère être sherpa, Retourne au Népal, Oh non… Ouf, pas là |

Le catalogue lit MP3, WAV, FLAC, AAC, M4A, OGG, OPUS, AIFF, AIF et WMA selon les décodeurs installés. Les nouveaux fichiers apparaissent après actualisation ou redémarrage. Les favoris et les récents sont stockés localement. Un projet portable copie les sources de la bibliothèque du projet, dont les sons déposés.

## Suivi du périmètre

| Fonction | État | Périmètre et limites |
| --- | --- | --- |
| Index sonore | Validé | 21 MP3 décodés, accents, dossier vide, sous-dossier, nouveau WAV, doublon et MP3 corrompu |
| Préécoute et dépôt | Testé | Recherche sans accent, lecture, arrêt, glisser-déposer, répétition, annulation et copie transportable. Le test vérifie l’avancement du lecteur, pas la qualité acoustique |
| Interface | Implémenté | Panneaux redimensionnables, recherche, grille et liste, favoris et récents, miniatures sur une partie des effets. Les cartes de sons ont leur forme d’onde |
| Effets visuels | Testé | Flou, vert, mono, miroir, négatif, détourage, pixelisation, miroir vertical, transparence, chaleur, froid, sépia, contraste, saturation, éclaircir, assombrir |
| Audio | Testé | Atténuation, amplification, silence, filtres 120 et 1 200 Hz, mono, balance gauche et droite, inversion de phase. Ciblage individuel ou mix. Vumètre stéréo et indicateur de saturation |
| Blocs | Testé | Identifiants, déplacements, bords, coupe, annulation et restauration. Le ciblage par clip suit la coupe. Un son détaché reprend ses traitements |
| Gestion des blocs | Implémenté | Renommer, désactiver, fixer, dupliquer, réordonner, copier-coller. Le collage autonome reprend la piste visuelle ou le mix audio. Les préréglages locaux mémorisent un effet |
| Images clés | Testé | Intensité des effets compatibles, atténuation, amplification, position et taille des masques. Linéaire, constante, accélération, décélération, progressive |
| Masques | Testé | Ellipse, rectangle, inversion et contour progressif. Les différences de mise à l’échelle et de filtre peuvent modifier le résultat entre aperçu et export |
| Suivi de zone | Testé | Cible synthétique de 60 images, centres de 25 à 70,83 % en X, export de la sélection de 10 images. Positions échantillonnées puis interpolées |
| Détection de visage | Implémenté | OpenCV local, un seul visage frontal. Qualité sur prises de vue réelles non validée. Pas de garantie d’anonymisation |
| Détourage | Testé | U²-Net local, sensibilité, contours, lissage et mélange temporel, cache temporaire et compteur. Les masques sont recalculés à la réouverture |
| Transitions | Testé | Noir, flash blanc, flou, balayage et fondu enchaîné. Création et annulation des cinq, export du fondu avec audio |
| Copies vidéo | Testé | Stabilisation, netteté, débruitage, correction automatique, vignette, grain, décalage RGB, VHS, distorsion, cinéma, vintage, zoom, interpolation 60 i/s et inversion |
| Copies audio | Testé | Nettoyage vocal, bruit, clics, sifflantes, porte, ronflement, LUFS, compression, limiteur, graves, aigus, écho, réverbération, grotte, hauteur, téléphone, radio, robot, sous-marin, vitesse, silences et inversion. Le test des 36 traitements vérifie la génération, sans validation perceptive exhaustive |
| Compilation | Validé | Développement et Release, lancement par Logixel.cmd, FFprobe et décodage des sorties |
| Packaging | Implémenté | Copie des sons locaux et des licences OpenCV, sortie personnalisable. Syntaxe PowerShell contrôlée. One Dir non exécuté sur demande |
| Composition | À faire | Calque traitant le composite final, groupes indépendants de pistes audio, multisélection de blocs, transitions supplémentaires et poignées de durée synchronisées |
| Animation | À faire | Images clés de toutes les transformations, éditeur Bézier, rebond et élasticité, multisélection de clés. La base du montage reste à 30 i/s |
| Masques et IA | À faire | Polygone, pinceau, booléens, retouches cheveux, suivi de plusieurs visages, suivi de texte, récupération d’occlusion et reprise de calcul interrompu |
| Couleurs et mouvement | À faire | Courbes RGB et HSL, import LUT, sélectivité des couleurs, flous directionnel et radial, recadrage intelligent, modèles de mouvement et styles créatifs restants |
| Audio avancé | À faire | Séparation voix et musique, isolation IA, réduction de réverbération, ducking automatique, repérage rythmique, raccourcissement vidéo synchronisé et égaliseur multipoints |
| Préréglages | À faire | Chaînes multi-effets, import et export des préréglages, application groupée |
| Performance | À faire | Résolution adaptative, accélération NVIDIA dédiée, cache disque configurable et mesures prolongées de pertes d’images. La chaîne CPU actuelle sert de référence |
| Compatibilité | À faire | Recette exhaustive HDR avec effets, anciens projets réels, toutes les échelles Windows, installation distribuée hors ligne et validation sur RTX 3060 |

## Mesures et contrôles

Trois essais alternés sous Windows avec une vidéo synthétique de trois secondes. Le scénario inclut le démarrage, 900 ms de lecture programmée, une capture puis la fermeture. La médiane avant modification, au commit c46119e, était de 1 664 ms et 199 Mio de pic mémoire. La version en cours de développement a donné 1 745 ms et 203 Mio. Les exécutables provenaient de volumes différents. Le pic concerne le processus principal uniquement. Ces essais ne mesurent pas les FPS. Le premier index des 21 sons a pris 1,70 s et la seconde passe 0,19 s.

Les commandes de développement comprennent --test-sounds, --test-effects, --test-track-mask, --test-transitions, --test-recipes, --test-interactions, --test-library-drop, --test-linked-audio, --test-relink et --test-4k. Le test --test-sounds suppose le catalogue local et les fichiers d’origine. Le script scripts/test-sounds.py accepte le chemin de ffmpeg.exe et utilise des données temporaires indépendantes.

FFprobe a confirmé les sorties H.264/AAC à 640 × 360 sur 90 images et 3 secondes, une vidéo UHD de 60 images en 1 seconde, la sélection de 10 images, et le WAV PCM de 4,6 secondes. Ces fichiers ont été relus intégralement avec FFmpeg. Le test à 125 % a également été exécuté avec le moteur de rendu logiciel.

Le suivi nécessite opencv-python-headless 4.13.0.92 dans le venv du projet. Les scripts de préparation l’installent. Le détecteur utilise le fichier de cascade frontal du paquet. Le modèle de détourage existant est conservé. La préparation initiale des dépendances peut nécessiter Internet.
