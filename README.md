# Logixel — édition Studio de test, Windows x64

Décompressez **tout** le ZIP dans un dossier accessible en écriture. Ouvrez **Logixel.exe** sans déplacer les DLL. Depuis la racine du dépôt, pour la livraison nommée Studio :

~~~powershell
.\dist\Logixel-Studio\Logixel.exe
~~~

Pour reconstruire dans un nouveau dossier horodaté, tester et créer le ZIP :

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\one.ps1
~~~

- [Premiers pas et raccourcis](docs/guide.md) · [Effets et sons](docs/effets-et-sons.md)
- [Installation et architecture](docs/architecture.md) · [Licences](docs/licensing.md)
- [Changements](CHANGELOG.md) · [Recette et limites](docs/recette.md)
- [Cahier des charges](docs/cahier-des-charges.md) · [Plan](docs/implementation-plan.md)

Un fichier .logixel référence des médias : conservez les originaux ou créez une copie transportable. Le ZIP contient le logiciel, pas vos montages. Version de test interne, non qualifiée pour une diffusion publique.
