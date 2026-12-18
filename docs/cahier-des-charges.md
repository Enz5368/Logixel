> **Mise à jour Studio, décembre 2026.** Critères Studio : conserver les sources, rouvrir le format v1, tester les interactions et comparer les exports avec et sans proxy. Les objectifs historiques ci-dessous ne valent pas validation. Voir [recette et limites](recette.md).

# Cahier des charges de Logixel pour Windows x64

La première livraison doit permettre de réaliser un montage multipiste entièrement hors ligne. Clipchamp sert de référence pour les gestes et la disposition. Logixel conserve une interface sombre, minimaliste et sans logo. Les critères ci-dessous portent sur les commandes accessibles dans la version de développement et sur le résultat exporté.

## 1. Modèle du montage

Aujourd’hui, importer un fichier le place immédiatement sur la timeline et le premier visuel devient un fond spécial. Corrige cette logique à la source dans le moteur, l’interface, la lecture, la sauvegarde et l’export.

Distingue trois objets :
- Le média source appartient à la bibliothèque. Il contient les informations sur le fichier, ses flux, sa durée, son orientation et sa miniature.
- Le clip est une utilisation de ce média dans le montage. Il possède son propre identifiant, sa piste, sa position temporelle, ses points d’entrée et de sortie, ses transformations, ses effets et ses éventuels liens audio-vidéo.
- La piste contient des clips. Son ordre vertical détermine l’ordre de composition des éléments visuels.

Le premier clip suit exactement les mêmes règles que les suivants. Je dois pouvoir commencer par une musique à 8 secondes, placer ensuite une vidéo à 12 secondes, puis ajouter une photo à 2 secondes. Les espaces vides sont autorisés. Déplacer ou supprimer une occurrence préserve le fichier source et toutes ses autres occurrences. La durée du montage suit le dernier clip, y compris si c’est de l’audio.

## 2. Disposition et navigation

Utilise un thème sombre dès le lancement, sobre et lisible, sans logo. Garde une identité Logixel originale. Utilise la capture Clipchamp fournie comme référence de disposition :
- En haut à gauche, une bibliothèque avec miniatures, noms, durées et sélection multiple. Les médias importés restent disponibles même si je les retire tous du montage.
- Au centre, un grand moniteur avec commandes de lecture, timecode et manipulation directe des éléments.
- À droite, les propriétés de l’élément sélectionné : transformation, recadrage, opacité, volume, fondus, vitesse, texte, couleur et effets selon son type.
- En bas, une vraie timeline multipiste avec règle commune, tête de lecture traversant les pistes, zoom temporel, défilement horizontal et vertical, miniatures vidéo et formes d’onde audio.
- Des accès identifiables aux médias, aux enregistrements, au texte, aux sous-titres, aux transitions, aux modèles et à l’export.

Les panneaux doivent rester utilisables sur une fenêtre réduite et avec la mise à l’échelle Windows. Prévois des raccourcis clavier, un focus visible et des libellés français compréhensibles.

## 3. Bibliothèque et placement des médias

- « Importer » et le dépôt de fichiers depuis l’Explorateur dans la bibliothèque ajoutent uniquement des sources. Importer dix fichiers laisse une timeline vide. Importer pendant un montage ne change ni ses clips ni leur position.
- Un clic sur une vignette permet de prévisualiser le média source sans modifier le montage. Le bouton « + » ajoute une occurrence à la tête de lecture sur la piste compatible choisie.
- Depuis la bibliothèque, je peux faire glisser une photo, une vidéo, un titre ou un son jusqu’au temps et à la piste de mon choix. Pendant le geste, affiche la silhouette du clip, le temps de dépôt et la piste cible. Relâcher doit produire exactement le résultat annoncé.
- Si je dépose dans l’espace sous les pistes, crée une nouvelle piste à cet endroit. Je peux ensuite déplacer le clip horizontalement ou verticalement et réordonner les pistes. Une piste visuelle située plus haut est rendue devant celles du dessous. Un titre transparent ne masque la vidéo que là où ses caractères sont dessinés.
- Une sélection de plusieurs médias se dépose à la suite dans l’ordre que j’ai choisi. Rends cet ordre visible avant le dépôt.
- Sur une zone vide, respecte le temps visé. En mode insertion, déposer entre deux clips de la même piste insère le nouveau et décale la suite de cette piste. Les autres pistes conservent leurs positions, sauf opération explicitement appliquée à un groupe lié.
- Le magnétisme peut être activé ou désactivé. Désactivé, le placement reste précis à l’image près. Gère le zoom, le défilement et l’auto-défilement près des bords pendant le geste. Je dois pouvoir déposer au-delà de la fin actuelle et créer un espace vide avant le clip.

## 4. Montage et composition

Permets de rogner un clip en tirant ses bords, de prolonger une photo, de déplacer une sélection, de copier-coller, de dupliquer et d’annuler ou rétablir les opérations. Supprimer laisse un trou. « Supprimer et refermer l’espace » est une commande distincte. Un déplacement continu à la souris constitue une seule opération d’annulation.

Affiche la vidéo sur sa rangée et son audio source juste en dessous, avec une forme d’onde. Leur lien doit survivre aux déplacements, coupes, sauvegardes et réouvertures. Un double-clic dans un clip le scinde à l’image cliquée avec son audio lié. Une musique ou une voix off qui passe au même instant reste intacte. Prévois « Détacher l’audio » pour pouvoir ensuite déplacer, rogner ou scinder le son seul.

Dans le moniteur, ajoute des poignées pour déplacer, redimensionner, recadrer et tourner le visuel sélectionné. Permets de superposer plusieurs vidéos, photos et titres, avec transparence et opacité. La composition et le mixage entendus ou vus dans l’aperçu doivent correspondre à l’export.

## 5. Création et enregistrement

- Texte et titres éditables, sous-titres manuels et transcription automatique locale. Je peux corriger le texte et ajuster les temps.
- Transitions, fondus audio et vidéo, vitesse et ralenti, volume par clip, filtres et réglages de couleur.
- Suppression d’arrière-plan exécutée localement et respect de la transparence dans la composition.
- Enregistrement d’écran, capture webcam et voix off avec choix des périphériques, aperçu, démarrage et arrêt. À la fin d’une capture, le résultat rejoint la bibliothèque. Pour une voix off enregistrée sur la timeline, montre explicitement où elle sera placée.
- Modèles de montage locaux et modifiables. Utiliser un modèle doit créer de véritables pistes, titres et clips remplaçables que je peux ensuite éditer.

## 6. Formats et fidélité des médias

Prends en charge les formats courants de vidéo, photo et audio Windows, iPhone et Samsung, notamment MOV, MP4, H.264, HEVC, JPEG, PNG, HEIC/HEIF, WAV, MP3 et AAC/M4A. Respecte l’orientation, le rapport d’image, les horodatages et la synchronisation, y compris sur les vidéos de téléphone à cadence variable.

- Une photo dure cinq secondes par défaut. Je peux ensuite régler librement sa durée.
- Pour un PDF ou un PowerPoint, affiche les pages ou diapositives dans la bibliothèque. Je peux en déposer une seule, plusieurs dans l’ordre choisi ou la présentation entière.
- Pour PowerPoint, distingue l’import en diapositives fixes du rendu animé. Le mode animé doit conserver et tester les animations et leurs minutages. Si un moteur local comme PowerPoint est nécessaire pour certaines présentations, détecte sa présence et explique précisément la dépendance. Ne transforme pas silencieusement une présentation animée en images fixes.
- Pour les Live Photos iPhone et Motion Photos Samsung, reconnais les composantes fixe et animée et permets de choisir laquelle utiliser. Pour les RAW, notamment DNG, vérifie le décodage de l’image en pleine définition. Pour le HDR, gère explicitement l’espace couleur, l’aperçu SDR si nécessaire et le profil d’export. Documente les variantes réellement testées.

## 7. Projets et fonctionnement hors ligne

Crée un format de projet local et versionné qui conserve bibliothèque, pistes, ordre des calques, clips, liens audio, coupes, transformations, texte et effets. Ajoute l’enregistrement manuel, la sauvegarde automatique, la récupération après fermeture imprévue et la relocalisation d’une source déplacée. L’enregistrement doit rester récupérable en cas d’interruption. Prévois un projet transportable contenant une copie de tous les médias nécessaires.

Tout le parcours utilisateur doit fonctionner sans réseau, y compris les sous-titres automatiques, la suppression d’arrière-plan et les modèles. Prévois les modèles et ressources nécessaires dans la distribution ou dans un pack installable depuis un disque local. Teste le premier lancement hors ligne. Aucun compte, clé API, service cloud ou téléchargement au premier usage ne doit être nécessaire.

## 8. Performances et export

Ma machine cible est un Intel Core i5-10400F avec 16 Go de DDR4 et une NVIDIA RTX 3060. Mesure la réactivité sur cette configuration quand elle est disponible. Ne suppose pas la présence d’un circuit graphique Intel intégré. Utilise l’accélération NVIDIA lorsque le matériel, le pilote et le codec la permettent. Prévois un chemin logiciel fonctionnel.

Pour garder le montage réactif, traite le décodage lourd, les miniatures, les formes d’onde, les proxies et la transcription hors du fil de l’interface. Borne les caches mémoire et disque. Mesure le délai avant le premier aperçu, la précision après un déplacement de la tête de lecture, les images perdues en lecture et la mémoire maximale. L’export final repart des originaux avec les transformations du projet.

Exporte le montage entier par défaut, avec une option distincte pour la sélection. Propose 16:9, 9:16, 1:1 et dimensions personnalisées, ainsi que le choix de résolution, cadence et qualité, jusqu’à 4K/60. Fournis également l’export audio seul, le GIF et le projet transportable. Affiche la progression, permets l’annulation et protège toute sortie préexistante en cas d’échec.

## 9. Recette de première livraison

Le test d’acceptation principal est le suivant :
1. J’importe ensemble une vidéo avec son, une photo et une musique. Trois éléments apparaissent dans la bibliothèque. La timeline reste vide.
2. Je dépose la vidéo à 10 s. Je peux déplacer ce tout premier clip à 12 s puis le remettre à 10 s. Son audio lié le suit. Je peux aussi le retirer et le reprendre depuis la bibliothèque.
3. Je dépose la même photo à 3 s puis à 18 s. Je prolonge la première occurrence. La seconde conserve sa position et sa durée. Je place un titre sur une piste supérieure : la vidéo reste visible derrière le texte.
4. Je place la musique à 8 s. Je double-clique sur la vidéo à 14 s. Seuls la vidéo et son audio lié sont scindés. Je déplace la partie droite indépendamment. Je détache ensuite son son et je vérifie qu’il peut être déplacé seul.
5. Je teste un dépôt sous les pistes, une insertion entre deux clips, la sélection multiple, l’annulation, la suppression simple et la suppression avec fermeture de l’espace. Je répète un déplacement après zoom et défilement de la timeline.
6. J’enregistre, ferme et rouvre le projet. Je vérifie les mêmes positions, durées, superpositions et liens. Je déplace un fichier source, le relocalise, puis ouvre une copie transportable depuis un autre dossier.
7. J’exporte le montage. Vérifie dans le fichier produit les images avant, pendant et après les superpositions, le début de la musique, la précision des coupes et la synchronisation. Une fenêtre qui s’ouvre ou un export qui se termine ne suffisent pas à valider le résultat.

Ajoute des recettes distinctes pour les captures écran/webcam, la voix off, les outils créatifs, les formats téléphone, les diapositives animées, la transcription hors ligne et le 4K/60. Utilise des médias représentatifs. Si un appareil, un fichier ou un environnement de test manque, indique exactement ce qui reste non vérifié.

Travaille dans le dépôt existant, préserve les changements locaux et réutilise C++, Qt Quick, MLT et FFmpeg lorsque cela sert ce fonctionnement. À la fin, fournis la version de développement lançable, les résultats des tests, les limites précises et la commande PowerShell pour construire manuellement le One Dir avec ses dépendances et ressources hors ligne. Laisse la génération du One Dir à mon initiative.

### Recettes complémentaires

| Parcours | Manipulation et résultat attendu |
|---|---|
| Capture et voix off | Choisir le microphone et la caméra, capturer dix secondes d’écran puis de webcam. Relire les deux sources depuis la bibliothèque. Enregistrer une voix off à 8 s, vérifier sa position et écouter le mix après réouverture. |
| Titres et effets | Sur une vidéo avec mouvement et son, placer un titre transparent, appliquer un fondu, ralentir un extrait et détacher son audio. Comparer aperçu et export avant, pendant et après chaque effet. Vérifier la lisibilité du titre et la continuité de la musique. |
| Transcription et détourage | Démarrer hors ligne avec les ressources livrées. Transcrire une phrase française, corriger un mot, décaler le sous-titre et exporter. Détourer une personne devant un fond contrasté et contrôler les contours sur une seconde piste. |
| Mobiles | Importer des originaux iPhone et Samsung avec rotation, cadence variable, image fixe et séquence animée. Choisir chaque composante. Contrôler orientation, durée et synchronisation au début et à la fin. Pour RAW, comparer les dimensions avec le fichier source. Pour HDR, relever les primaires, le transfert et la profondeur du résultat. |
| Présentations | Importer un PDF multipage et une présentation avec animation minutée. Déposer les pages 3 puis 1, puis la présentation entière. Comparer l’ordre, la durée et les instants de l’animation avec la lecture PowerPoint. |
| Export | Exporter une seconde en 3840 × 2160 à 60 i/s et compter 60 images. Répéter en vertical, en carré, en audio seul et en GIF. Annuler un export en cours et vérifier l’intégrité du fichier préexistant. |
| Portabilité et performances | Ouvrir la copie transportable sur un poste Windows déconnecté. Relever versions et matériel, temps de premier aperçu, images perdues, erreur de recherche à l’image et pic de mémoire pendant une session de montage. |

### État de la version de développement

La recette automatisée exerce un glisser-déposer avec la souris dans la fenêtre Qt. Elle vérifie ensuite plusieurs opérations via le contrôleur de l’éditeur, notamment l’insertion, l’annulation, le détachement et la sauvegarde. Des essais distincts ont porté sur la transcription française locale, le rendu PowerPoint et un export 4K à 60 i/s.

Ctrl + clic sélectionne plusieurs clips. Leur déplacement horizontal conserve les écarts et s’annule en une opération. Le double-clic coupe aussi un son détaché. Les essais du contrôleur vérifient ces opérations et la conservation des identifiants après annulation. Le déplacement groupé refuse une collision avec un visuel extérieur au groupe sur une même piste.

Dans la bibliothèque, « Afficher les pages » déplie un document. Les pages peuvent être sélectionnées dans l’ordre souhaité avec Ctrl. Sur un PDF synthétique, la première page prolongée à six secondes est encore visible à 5,5 s. La seconde apparaît à 6 s dans le fichier exporté.

« Extraire la séquence animée » crée un MP4 depuis un MOV homonyme ou une séquence intégrée dans un JPEG avec marqueur de mouvement. Les essais ont utilisé des fichiers synthétiques. Le rapprochement par nom peut proposer une vidéo homonyme indépendante.

Le profil HDR encode en AV1 10 bits PQ BT.2020. Sur une mire PQ identifiée en entrée, le pic mesuré reste à 937 sur 1 023 et la sortie contient 60 images en une seconde. L’éditeur utilise une base temporelle de 30 images par seconde. Une source sans indication de transfert est traitée comme SDR.

La recette complète reste ouverte. Les essais sur les originaux mobiles, les animations et minutages de présentations complexes, les captures physiques, les performances sur i5-10400F et RTX 3060 et le premier démarrage sur Windows vierge hors ligne restent à réaliser. Le poste de vérification utilise un Ryzen 5 5600X et une Radeon RX 6650 XT. Les modèles se limitent à des séquences de titres et les transitions aux fondus. Le décodage de certains médias et la création des miniatures peuvent encore bloquer l’interface.
