# Krumb sur Bela

Projet C++ autonome pour Bela. Il réutilise le moteur Granola et les réglages de
Krumb. Il se lance depuis le terminal ou au démarrage de la carte. Il ne
nécessite ni Qt ni interface graphique.

## Installation

Il faut une installation Bela avec un compilateur et une bibliothèque standard
compatibles C++20 (par exemple GCC 11 ou plus récent), ainsi que les en-têtes
de libsndfile (`libsndfile1-dev` sous Debian). Si l'image Bela embarque une
version plus ancienne de GCC, un outil C++20 doit être disponible sur la carte.

Depuis la racine du dépôt, initialisez les sous-modules puis exportez les sources
dans un nouveau dossier. L’export inclut les sources OSC et OSCQuery de
pxs-core utilisées par Krumb. Si vous partez de l’archive déjà exportée,
décompressez-la et passez directement au transfert.
Copiez un son en tant que `sample.wav` dans ce dossier ou indiquez son chemin
dans `krumb.conf`, puis transférez le dossier sur Bela.

```sh
git submodule update --init --recursive
bash Bela/export.sh KrumbBela
# Ajoutez votre sample.wav dans KrumbBela.
scp -r KrumbBela root@bela.local:/root/Bela/projects/
ssh root@bela.local
```

Sur Bela, lancez le projet avec les commandes suivantes. Le nom de l'hôte et le
chemin de l'installation peuvent varier selon votre configuration.

```sh
cd /root/Bela
make PROJECT=KrumbBela COMPILER=gcc 'CPPFLAGS=-std=c++20 -pthread -Iprojects/KrumbBela/src -Iprojects/KrumbBela/src/compat -Iprojects/KrumbBela/src/granola -Iprojects/KrumbBela/src/pxs-faust/src -Iprojects/KrumbBela/src/pxs-faust/include -Iprojects/KrumbBela/pxs-core/include -Iprojects/KrumbBela/pxs-core/src -Iprojects/KrumbBela/pxs-core/third_party' LDLIBS=-lsndfile run
```

## Bruit et entrée audio

Utilisez `sound/source = pink-noise` pour jouer sans fichier. Pour jouer l'entrée physique de Bela, ajoutez `live_history = 5`, `10` ou `20` et choisissez `sound/source = live`. Avec `live_history = 0`, la capture de l'entrée est désactivée. Le client de bureau affiche les crêtes des sorties de Bela via OSCQuery.

Pour jouer sur Bela une prise réalisée sur le bureau, exportez-la en WAV puis indiquez son chemin dans `sample`.

## Jeu et réglages

Par défaut, Krumb joue en continu dès le démarrage. Pour jouer au clavier,
repérez le port MIDI avec `amidi -l`, renseignez `midi` dans `krumb.conf` et
décommentez `play/continuous = 0` et `play/on_midi = triggerpitch`.
Branchez le clavier avant de lancer le projet.

Les paramètres reprennent les adresses de Krumb, avec ou sans la barre oblique initiale. Les choix acceptent leur clé textuelle ou leur indice à partir de
zéro. Les booléens prennent `0` ou `1`. Les valeurs et leurs plages sont
définies dans [params.hpp](../src/params.hpp). Redémarrez le projet après une
modification du fichier. `output/outputs` peut aller de 1 au nombre de sorties
physiques disponibles, dans la limite de 64. Les autres sorties reçoivent du
silence, sauf en mono où Krumb recopie la sortie sur la deuxième voie.

Pour lire un dossier, réglez `sound/source = folder` et indiquez son chemin avec
`folder = sounds`. Bela charge les WAV, AIFF, FLAC et Ogg trouvés dans ce dossier
au démarrage et les trie par nom. Indiquez à la fois `sample` et `folder`
pour pouvoir basculer entre les deux par OSC. Pour charger uniquement le dossier,
commentez la ligne `sample`. En mode fichier, le décodage dépend des formats
disponibles dans libsndfile. Les sons sont rééchantillonnés à la fréquence audio
de Bela et gardés en mémoire, avec un budget de 64 Mio pour les échantillons
chargés. Les chemins relatifs partent du dossier du projet sur la carte.

L’édition des projets et des presets reste disponible dans la version de bureau. Avec une carte Bela classique, commencez
avec une densité modérée et ajustez la taille de bloc et la polyphonie selon la
charge de votre patch.

## OSC et OSCQuery

Envoyez les commandes OSC à `bela.local:9000` en UDP. Dans un client OSCQuery,
ajoutez manuellement `http://bela.local:9001` ou l’adresse IP de votre carte.
Les deux ports se règlent dans `krumb.conf` avec `osc_port` et
`oscquery_port`. Krumb ne démarre pas si l'un d'eux est déjà pris. Réglez les
deux à `0` pour désactiver le réseau de Krumb.

| Adresse OSC | Arguments |
| --- | --- |
| `/play/density` | `f 4.0` |
| `/grain/duration_mode` | `s time` |
| `/sound/source` | `s folder` si les deux sources sont chargées |
| `/play/trigger` | aucun argument, ou `N` |
| `/midi/note` | `i i`, note et vélocité (0 relâche la note) |

OSCQuery publie l’arborescence, les valeurs courantes, les types, les plages
et les choix. Les lectures se font en HTTP ; un client peut aussi ouvrir un
WebSocket sur le même port et suivre des paramètres avec `LISTEN`. Les niveaux
de sortie (`/meters/output/…`) ne sont pas poussés : lisez-les en HTTP. Testez depuis
l’ordinateur qui contrôle Bela.

```sh
curl 'http://bela.local:9001/?HOST_INFO'
curl 'http://bela.local:9001/play/density?VALUE'
```

Bela écoute en IPv4 sur ses interfaces réseau. Utilisez un réseau de confiance.
Le serveur s'annonce en mDNS sous le nom « Krumb Bela » (`_oscjson._tcp` et
`_osc._udp`).

## Piloter Bela depuis Krumb

Lancez Krumb sur la carte, puis choisissez **Engine → Connect to Bela…**
dans l’application de bureau. Saisissez `http://bela.local:9001` ou l’adresse
OSCQuery de la carte. Les réglages affichés sont lus sur Bela et les commandes,
le déclencheur et le clavier envoient de l’OSC à la carte. Choisissez
**Engine → Use local engine** pour retrouver la session locale.

Les sons sont chargés sur la carte au démarrage. En mode distant, la sélection
des sons du dossier se fait par numéro. La forme d’onde, le niveau et les voix
du moteur local sont masqués.
