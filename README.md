# UltiLight V2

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

## Diagnostics dans LaraHome

Le nœud par défaut est 1. Les enfants 50 (variateur 1, adresse 0x3E) et 51
(variateur 2, adresse 0x3F) publient chacun un SET V_TEXT toutes les 60 secondes.
Une erreur peut provoquer un rapport anticipé après un délai minimal de 5 secondes
depuis le rapport précédent.

- `OK e=49` indique qu’aucune erreur n’a été relevée durant les 60 dernières secondes.
  Ce statut ne prouve pas qu’une écriture a eu lieu.
- `ERR c=2 e=49` indique un défaut récent d’acquittement de l’adresse.
  Le code 3 concerne les données, le code 5 un dépassement du délai.
- Le compteur non signé de 16 bits appartient au variateur. Il compte les écritures
  échouées, y compris les tentatives répétées. Il repart à zéro à l’initialisation
  et après 65 535. Plusieurs rapports peuvent décrire le même incident.

Le nom V2 désigne cette génération du projet PlatformIO. La constante RELEASE
annoncée à MySensors reste 0.1 pour correspondre au firmware fourni.
