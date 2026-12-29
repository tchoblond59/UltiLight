# UltiLight V2.3

Firmware PlatformIO pour une carte **Arduino Uno** utilisée comme noeud
**MySensors RFM69**. Le noeud pilote deux modules I2C **4CH AC LED Dimmer**
et quatre relais câblés sur les entrées analogiques restantes.

Le projet est pensé pour Home Assistant via MySensors: chaque canal de lumière,
chaque relais, les paramètres de dimming et les statuts I2C sont présentés au
contrôleur.

![Arduino UNO R3](https://docs.arduino.cc/static/bcc9ff87c195de70ed7e0731050bd9ca/image.svg)

## Matériel

- Arduino Uno / ATmega328P
- Radio RFM69, configurée en `RFM69_915MHZ`
- 2 modules **I2C 4CH AC LED Dimmer Module**
  - Produit: <https://lectronz.com/products/i2c-4ch-ac-led-dimmer-module>
  - 4 canaux AC dimmables par module
  - Interface I2C 100 kHz
  - Alimentation logique 3.3 V ou 5 V
  - Adresses I2C sélectionnables par switch
  - Jusqu'à 8 modules sur le même bus I2C selon la page produit
- 4 relais basse tension commandés par GPIO

![Module I2C 4CH AC LED Dimmer - câblage](https://image.ibb.co/m2vBjb/wiring.png)

## Sécurité secteur

Les modules dimmer travaillent avec du **110/240 VAC**. Le câblage secteur doit
être fait hors tension, dans un boîtier adapté, avec borniers correctement
isolés, protection électrique adaptée et respect des règles locales. La partie
Arduino/I2C est basse tension; la partie AC des dimmers ne doit jamais être
accessible en fonctionnement.

## Architecture

```text
Home Assistant
      |
      | MySensors / Gateway
      |
Arduino Uno + RFM69
      |
      +-- I2C SDA/SCL --> Dimmer 1, adresse 0x3E, 4 canaux
      |
      +-- I2C SDA/SCL --> Dimmer 2, adresse 0x3F, 4 canaux
      |
      +-- GPIO A0..A3 --> 4 relais
```

Le bus I2C est partagé entre les deux modules dimmer. Les broches `A4` et `A5`
de l'Arduino Uno sont donc réservées au bus I2C:

| Arduino Uno | Fonction |
| --- | --- |
| `A4` / `D18` | SDA |
| `A5` / `D19` | SCL |
| `5V` | VCC logique des modules dimmer |
| `GND` | GND logique commun |

Les relais n'utilisent volontairement que `A0` à `A3`.

## Câblage I2C des dimmers

Chaque module I2C 4CH AC LED Dimmer expose les broches suivantes côté logique:

![Description des pins du module dimmer](https://image.ibb.co/h9p44b/description.png)

| Module dimmer | Arduino Uno |
| --- | --- |
| `VCC` | `5V` ou `3.3V` selon installation |
| `GND` | `GND` |
| `SDA` | `A4` / `SDA` |
| `SCL` | `A5` / `SCL` |

Adresses utilisées par le firmware:

| Module | Adresse I2C | Enfants MySensors |
| --- | ---: | --- |
| Dimmer 1 | `0x3E` | `10` à `13` |
| Dimmer 2 | `0x3F` | `20` à `23` |

Le firmware envoie au module deux octets utiles par commande:

```text
BASE_CH + channel
100 - level
```

Avec `BASE_CH = 0x80`, `channel = 0..3`, et `level = 0..100`.

## Relais

Les relais sont présentés comme interrupteurs binaires MySensors.

| Relais | Pin Arduino | Child ID MySensors |
| --- | --- | ---: |
| Relay 1 | `A0` | `14` |
| Relay 2 | `A1` | `15` |
| Relay 3 | `A2` | `16` |
| Relay 4 | `A3` | `17` |

`A4` et `A5` ne doivent pas être utilisés pour les relais, car ils portent le
bus I2C.

## Présentation MySensors

| Type | Child IDs | Description |
| --- | --- | --- |
| `S_DIMMER` | `10..13` | 4 canaux du dimmer I2C 1 |
| `S_DIMMER` | `20..23` | 4 canaux du dimmer I2C 2 |
| `S_CUSTOM` | `30..45` | Configuration des canaux du dimmer 1 |
| `S_CUSTOM` | `60..75` | Configuration des canaux du dimmer 2 |
| `S_INFO` | `50` | Statut I2C du dimmer 1 |
| `S_INFO` | `51` | Statut I2C du dimmer 2 |
| `S_BINARY` | `14..17` | Relais `A0..A3` |

## Commandes des lumières

Chaque canal dimmer accepte:

| V_TYPE | Effet |
| --- | --- |
| `V_PERCENTAGE` | Définit le niveau demandé en pourcentage |
| `V_STATUS = true` | Allume à 100 % |
| `V_STATUS = false` | Force l'arrêt à 0 %, même si un minimum anti-scintillement est configuré |

Le minimum anti-scintillement ne s'applique qu'aux niveaux allumés. Il sert à
éviter les valeurs trop basses qui font clignoter certains spots LED dimmables.

## Lecture des réglages depuis LaraHome

Depuis la version 2.2, une demande MySensors `C_REQ/V_TEXT` sur une sortie 10 à 13 ou 20 à 23 permet de lire les quatre réglages actifs sans modifier la sortie ni l’EEPROM. La charge utile est `R` suivie de 12 chiffres hexadécimaux majuscules identifiant la demande.

La réponse `C_SET/V_TEXT` sur la même sortie contient `S`, le même identifiant puis quatre octets hexadécimaux dans l’ordre durée en secondes, minimum, maximum, fondu activé (00 ou 01). Par exemple, `S012345ABCDEFFF0C5F00` indique 255 secondes, 12 %, 95 % et un fondu désactivé.

## Variables de configuration

Chaque enfant `S_CUSTOM` expose les variables suivantes:

| V_TYPE | Signification | Valeur |
| --- | --- | --- |
| `V_VAR1` | Durée d'une transition 0-100 % | secondes |
| `V_VAR2` | Niveau minimum anti-scintillement | `0..100` |
| `V_VAR3` | Niveau maximum autorisé | `0..100` |
| `V_VAR4` | Transition progressive activée | `0` ou `1` |

Ces valeurs sont sauvegardées en EEPROM. Après redémarrage, la carte recharge
la configuration et la renvoie à Home Assistant.

## Exemples de trames MySensors MQTT

Avec un gateway MySensors MQTT, le format le plus courant des topics est:

```text
mygateway1-in/<node_id>/<child_id>/<command>/<ack>/<type>
mygateway1-out/<node_id>/<child_id>/<command>/<ack>/<type>
```

Dans ce projet:

- `node_id = 1`
- `command = 1` correspond à `C_SET`
- `ack = 0` signifie pas de demande d'ack

Les exemples ci-dessous utilisent le préfixe `mygateway1-in`. Adapte-le si ton
gateway utilise un autre préfixe MQTT.

### Allumer, éteindre et dimmer

Allumer le canal 1 du dimmer 1 à 100 %:

```text
Topic:   mygateway1-in/1/10/1/0/2
Payload: 1
```

Éteindre le canal 1 du dimmer 1:

```text
Topic:   mygateway1-in/1/10/1/0/2
Payload: 0
```

Mettre le canal 1 du dimmer 1 à 45 %:

```text
Topic:   mygateway1-in/1/10/1/0/3
Payload: 45
```

Mettre le canal 4 du dimmer 2 à 70 %:

```text
Topic:   mygateway1-in/1/23/1/0/3
Payload: 70
```

Types utilisés:

| Type MySensors | Numéro MQTT | Rôle |
| --- | ---: | --- |
| `V_STATUS` | `2` | On/off |
| `V_PERCENTAGE` | `3` | Niveau `0..100` |

### Variables spéciales

Les variables spéciales sont envoyées aux enfants de configuration. Chaque
paramètre a son propre enfant pour que Home Assistant affiche des noms clairs:

| Canal physique | Lumière | Fade `V_VAR1` | Min `V_VAR2` | Max `V_VAR3` | Fade enabled `V_VAR4` |
| --- | ---: | ---: | ---: | ---: | ---: |
| Dimmer 1 CH1 | `10` | `30` | `31` | `32` | `33` |
| Dimmer 1 CH2 | `11` | `34` | `35` | `36` | `37` |
| Dimmer 1 CH3 | `12` | `38` | `39` | `40` | `41` |
| Dimmer 1 CH4 | `13` | `42` | `43` | `44` | `45` |
| Dimmer 2 CH1 | `20` | `60` | `61` | `62` | `63` |
| Dimmer 2 CH2 | `21` | `64` | `65` | `66` | `67` |
| Dimmer 2 CH3 | `22` | `68` | `69` | `70` | `71` |
| Dimmer 2 CH4 | `23` | `72` | `73` | `74` | `75` |

Configurer une transition 0-100 % de 8 secondes sur Dimmer 1 CH1:

```text
Topic:   mygateway1-in/1/30/1/0/24
Payload: 8
```

Définir le minimum anti-scintillement à 12 % sur Dimmer 1 CH1:

```text
Topic:   mygateway1-in/1/31/1/0/25
Payload: 12
```

Définir le maximum à 85 % sur Dimmer 1 CH1:

```text
Topic:   mygateway1-in/1/32/1/0/26
Payload: 85
```

Désactiver la transition progressive sur Dimmer 1 CH1:

```text
Topic:   mygateway1-in/1/33/1/0/27
Payload: 0
```

Réactiver la transition progressive sur Dimmer 1 CH1:

```text
Topic:   mygateway1-in/1/33/1/0/27
Payload: 1
```

Types utilisés:

| Type MySensors | Numéro MQTT | Rôle |
| --- | ---: | --- |
| `V_VAR1` | `24` | Durée du fade en secondes |
| `V_VAR2` | `25` | Minimum anti-scintillement |
| `V_VAR3` | `26` | Maximum |
| `V_VAR4` | `27` | Fade activé (`1`) ou désactivé (`0`) |

Après réception, le noeud renvoie la valeur réellement appliquée sur le topic
`mygateway1-out/...`, ce qui permet à Home Assistant de resynchroniser
l'affichage.

## Gestion I2C

Le firmware active un timeout I2C:

```cpp
Wire.setWireTimeout(I2C_TIMEOUT_US, true);
```

En cas d'erreur:

- l'écriture est retentée;
- le compteur d'erreurs est incrémenté;
- le bus peut être récupéré par impulsions sur `SCL`;
- le statut distant est envoyé via `S_INFO`.

Exemples de statuts remontés:

```text
OK e=0
ERR c=5 e=12
```

`c` est le dernier code d'erreur I2C, `e` est le compteur total d'erreurs depuis
le dernier démarrage.

## Build et upload

Installer PlatformIO, puis compiler:

```powershell
platformio run
```

Uploader vers l'Arduino Uno:

```powershell
platformio run --target upload
```

Moniteur série:

```powershell
platformio device monitor
```

## Fichiers importants

| Fichier | Rôle |
| --- | --- |
| `src/main.cpp` | Initialisation, présentation MySensors, boucle principale |
| `src/Dimmer.cpp` | Transitions, I2C, EEPROM, statuts |
| `src/Relay.cpp` | Commande des relais |
| `src/MyNodeDefinition.h` | IDs, adresses et constantes du noeud |
| `platformio.ini` | Configuration PlatformIO et dépendance MySensors |

## Sources

- Arduino UNO R3: <https://docs.arduino.cc/hardware/uno-rev3/>
- Pinout Arduino UNO R3: <https://docs.arduino.cc/resources/pinouts/A000066-full-pinout.pdf>
- Module I2C 4CH AC LED Dimmer: <https://lectronz.com/products/i2c-4ch-ac-led-dimmer-module>

## Diagnostics V2.1 et compatibilité V2

Le firmware annonce `2.1` et garde le plan d’adressage, le format EEPROM et les
commandes SET de la V2. Le firmware V2 reste disponible au [commit f48e6c9](https://github.com/tchoblond59/UltiLight/tree/f48e6c9).
Le mode normal ne force aucun niveau au démarrage. La première commande explicite
d’un canal est appliquée directement, faute de niveau initial connu. Les commandes
suivantes utilisent le fondu configuré. Après une panne, la dernière consigne en
attente peut donc être appliquée lors du retour du module. Utiliser V_STATUS à 0
pour forcer l’arrêt même si le minimum configuré est positif.

- Une sonde sans octet de données teste chaque adresse après 15 secondes d’inactivité.
  Les adresses par défaut sont 0x3E (enfant 50) et 0x3F (enfant 51).
- Chaque transaction échouée incrémente le compteur d’erreurs du module.
  Un incident regroupe les échecs consécutifs jusqu’au prochain acquittement.
  Les délais après 1 à 3, 4 à 10, 11 à 30 puis plus de 30 échecs sont de
  1, 5, 15 et 60 secondes. Les autres adresses continuent d’être traitées.
- [I2cBusManager](src/I2cBusManager.cpp) coordonne les récupérations sur timeout.
  Le délai commun est de 250 ms. Après désactivation de Wire, la procédure
  libère les lignes, attend SCL et tente jusqu’à neuf impulsions si SDA reste basse.
  Elle compte une récupération si les deux lignes sont hautes après STOP.
  Un simple refus d’adresse (code 2) ne déclenche pas cette procédure.
- V_STATUS et V_PERCENTAGE du canal sont publiés à l’arrivée au niveau acquitté.
  Un ACK confirme une transaction I²C. La luminosité physique n’est pas mesurée.

### Format des rapports

Depuis la V2.3, chaque variateur transmet les quatre SET au démarrage et lors des changements de code I²C (apparition, évolution ou fin de défaut), avec au moins cinq secondes entre rapports. Les échecs répétés de même code sont comptés localement. Un réglage du variateur ne provoque aucun rapport de diagnostic.

En régime stable, chaque enfant 50 ou 51 émet seulement un SET V_VAR4 (27) toutes les cinq minutes, décalé par rapport à l’autre enfant. La valeur H suivie de deux chiffres hexadécimaux donne le code I²C courant, sans compteur. Les signaux de présence attendent dix secondes sans commande. Installer le plugin compatible avant de flasher la carte pour éviter une fausse alerte de silence.
Les champs complémentaires sont en hexadécimal majuscule, de largeur fixe,
chiffre de poids fort en premier. La longueur maximale est de 23 octets.

| Type | Exemple | Contenu |
| --- | --- | --- |
| 47 V_TEXT | `ERR c=2 e=49` ou `OK e=49` | Format historique, compteur modulo 65 536, erreur en cours ou incident bref pendant la temporisation |
| 24 V_VAR1 | `D000000010000000102000F` | D, erreurs (8), incidents (8), code courant (2), secondes depuis ACK (4) |
| 25 V_VAR2 | `U00000E100000000204` | U, secondes de fonctionnement (8), récupérations communes (8), MCUSR (2) |
| 26 V_VAR3 | `L4BFFFFFF32FFFFFF` | L, consignes puis dernières écritures acquittées, quatre canaux par groupe, deux chiffres par canal |

Le code courant 00 indique une transaction réussie. Un incident bref est signalé avant son retour à la normale. Codes 1 à 5 dans l’ordre des erreurs
Wire (taille, adresse, données, autre, timeout). FFFF signifie qu’aucun ACK n’a été
reçu, FFFE signifie au moins 65 534 secondes. FF indique un niveau inconnu.
Les compteurs 32 bits sont réinitialisés au démarrage. MCUSR peut avoir été effacé
par le bootloader. Zéro signifie cause inconnue. Les indicateurs de reset sont
lus au démarrage du programme, sans modification de l’EEPROM.

### Validation avant installation

Exécuter `tests/run` avec g++ et `pio run -e uno`. La simulation utilise le code
des variateurs et du bus avec une horloge et des périphériques simulés.
Sur un banc isolé, vérifier avant mise en service les deux adresses, la sonde sans
données, le retour après absence, les niveaux et les rapports radio. Vérifier la
réception des quatre trames par le contrôleur. Aucun test logiciel ne valide le
câblage ou la charge réelle. [LaraLight](https://github.com/tchoblond59/LaraLight)
à partir de 2.4 interprète les deux générations sans changer les capteurs.
