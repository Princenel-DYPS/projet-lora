# 📡 Contrôle sans fil LoRa de paramètres environnementaux

> Projet académique : cours **Projets de systèmes embarqués** (Étape 5)
> Deux ESP32 Heltec WiFi LoRa 32 V2 · capteur BME280 · liaison LoRa point-à-point bidirectionnelle · serveur web asynchrone

![Plateforme](https://img.shields.io/badge/plateforme-ESP32-blue)
![Framework](https://img.shields.io/badge/framework-Arduino-00979D)
![Outil](https://img.shields.io/badge/build-PlatformIO-orange)
![Radio](https://img.shields.io/badge/radio-LoRa%20868%20MHz-green)
![Langue](https://img.shields.io/badge/langue-fran%C3%A7ais-lightgrey)

---

## Table des matières

1. [Présentation](#1-présentation)
2. [Objectifs et exigences](#2-objectifs-et-exigences)
3. [Pourquoi LoRa ?](#3-pourquoi-lora-)
4. [Architecture matérielle](#4-architecture-matérielle)
5. [Architecture logicielle](#5-architecture-logicielle)
6. [Protocole de communication LoRa](#6-protocole-de-communication-lora)
7. [Explication détaillée du code : émetteur](#7-explication-détaillée-du-code--émetteur-loratempsensor)
8. [Explication détaillée du code : récepteur / serveur web](#8-explication-détaillée-du-code--récepteur--serveur-web-lora-webserver)
9. [La page web](#9-la-page-web)
10. [Parcours complet d'un seuil d'alarme](#10-parcours-complet-dun-seuil-dalarme)
11. [Bibliothèques utilisées](#11-bibliothèques-utilisées)
12. [Installation, compilation et téléversement](#12-installation-compilation-et-téléversement)
13. [Configuration Wi-Fi (WPA2 Entreprise)](#13-configuration-wi-fi-wpa2-entreprise)
14. [Structure du dépôt](#14-structure-du-dépôt)
15. [Historique du travail réalisé](#15-historique-du-travail-réalisé)
16. [Tests et démonstration](#16-tests-et-démonstration)
17. [Dépannage](#17-dépannage)
18. [Limites et améliorations possibles](#18-limites-et-améliorations-possibles)
19. [Crédits et références](#19-crédits-et-références)

---

## 1. Présentation

Ce système mesure la **température**, l'**humidité** et la **pression atmosphérique** avec un capteur BME280, puis transmet ces mesures sans fil grâce à la modulation **LoRa** (*Long Range*). Une seconde carte reçoit les mesures et les publie sur une **page web** accessible depuis n'importe quel navigateur du réseau Wi-Fi.

La page web permet aussi de **choisir un seuil d'alarme de température** à l'aide d'un curseur. Ce seuil est renvoyé au capteur par LoRa : la communication est donc **bidirectionnelle**.

| Carte | Nom du projet | Rôle | Adresse LoRa |
|---|---|---|---|
| ESP32 n° 1 | `LoraTempSensor` | Émetteur : lit le BME280, envoie les mesures, reçoit le seuil | `0x2` |
| ESP32 n° 2 | `Lora WebServer` | Récepteur : décode les mesures, héberge la page web, envoie le seuil | `0x1` |

Le projet s'appuie sur le tutoriel [ESP32 LoRa Sensor Web Server](https://randomnerdtutorials.com/esp32-lora-sensor-web-server/) de Random Nerd Tutorials, adapté par le professeur aux cartes Heltec (écran OLED intégré), puis **complété et corrigé par notre groupe**.

## 2. Objectifs et exigences

Exigences de la consigne :

| # | Exigence | État |
|---|---|---|
| E1 | Installer les bibliothèques, compiler et téléverser les deux codes fournis | ✅ |
| E2 | Lire le BME280 (SDA = 4, SCL = 15, adresse I2C `0x77`) et transmettre les mesures par LoRa | ✅ |
| E3 | Afficher les mesures sur une page web servie depuis le SPIFFS par un serveur asynchrone | ✅ |
| E4 | Construire, côté serveur, un message LoRa dont la charge utile est **`TemperatureAlarm :TT`** (`TT` = valeur entière du curseur, en °C) | ✅ |
| E5 | Voir **`TemperatureAlarm :TT`** dans le terminal série du capteur à la réception | ✅ |

Objectifs ajoutés par le groupe :

- fiabiliser la réception (vérification de la longueur et des adresses) ;
- corriger le décodage des mesures et la lecture du RSSI ;
- synchroniser l'envoi du seuil pour éviter les collisions radio ;
- se connecter au Wi-Fi de l'école (WPA2 Entreprise).

## 3. Pourquoi LoRa ?

LoRa est une modulation radio à **étalement de spectre par chirp** (*Chirp Spread Spectrum*) conçue pour l'Internet des objets :

| Critère | LoRa | Wi-Fi | Bluetooth LE |
|---|---|---|---|
| Portée | plusieurs km (jusqu'à ~15 km en zone rurale) | ~50 m | ~10–50 m |
| Débit | faible (0,3–50 kbit/s) | très élevé | moyen |
| Consommation | très faible | élevée | faible |
| Usage typique | capteurs distants, faible volume de données | navigation, vidéo | objets portables |

Nos mesures font une vingtaine d'octets par seconde : LoRa est donc idéal. Le **Wi-Fi** sert seulement à rendre la page web accessible à l'utilisateur.

> **LoRa ≠ LoRaWAN.** LoRaWAN est un protocole réseau (passerelles, serveur de réseau, classes A/B/C, chiffrement). Ici, nous utilisons **LoRa brut en point-à-point**, avec notre propre petit en-tête d'adressage (section 6).

Caractéristiques importantes pour le code :

- **Half-duplex** : une carte qui émet ne peut pas recevoir au même moment. Cela explique la synchronisation de la section 8.6.
- **Bande ISM** : 868 MHz en Europe, 915 MHz en Amérique du Nord. Les **deux** cartes doivent utiliser la même bande.

## 4. Architecture matérielle

### 4.1 Vue d'ensemble

```
 ┌──────────────────────┐                          ┌──────────────────────┐
 │ Heltec LoRa 32 V2    │  ① mesures, chaque 1 s   │ Heltec LoRa 32 V2    │
 │ LoraTempSensor       │ ───────────────────────▶ │ Lora WebServer       │
 │ adresse 0x2          │                          │ adresse 0x1          │
 │ OLED : dernier msg   │ ◀─────────────────────── │ OLED : adresse IP    │
 └──────────┬───────────┘  ② seuil d'alarme        └──────────┬───────────┘
            │ I2C (SDA 4 / SCL 15)                            │ Wi-Fi (WPA2 Entreprise)
     ┌──────┴──────┐                                   ┌──────┴──────┐
     │  BME280     │                                   │ Navigateur  │
     │  (0x77)     │                                   │ page web    │
     └─────────────┘                                   └─────────────┘

 ① "22.45;41.20;1013.25"      ② "TemperatureAlarm :25"      (LoRa 868 MHz, half-duplex)
```

### 4.2 La carte Heltec WiFi LoRa 32 V2

| Composant intégré | Détail |
|---|---|
| Microcontrôleur | ESP32 double cœur Xtensa LX6, 240 MHz, 520 Ko de SRAM |
| Radio LoRa | Semtech SX1276 (bus SPI) |
| Écran | OLED 0,96" 128×64, contrôleur SSD1306 (I2C, adresse `0x3C`) |
| Connectivité | Wi-Fi 802.11 b/g/n, Bluetooth |
| LED | LED intégrée (`LED_BUILTIN`, GPIO 25), allumée pendant chaque émission |

### 4.3 Broches utilisées

**Module LoRa (interne à la carte, SPI)**

| Signal | GPIO |
|---|---|
| SCK | 5 |
| MISO | 19 |
| MOSI | 27 |
| SS / NSS | 18 |
| RST | 14 |
| DIO0 (interruption de réception) | 26 |

**Écran OLED (interne)**

| Signal | GPIO |
|---|---|
| SDA | 4 |
| SCL | 15 |
| RST | 16 |

**Capteur BME280 (externe, carte émettrice)**

| BME280 | ESP32 Heltec |
|---|---|
| VCC / VIN | 3,3 V |
| GND | GND |
| SDA | GPIO **4** |
| SCL | GPIO **15** |

Adresse I2C : **`0x77`**. Le capteur partage les broches 4/15 avec l'OLED : les deux périphériques coexistent sur le même bus I2C grâce à leurs adresses différentes (`0x77` et `0x3C`).

## 5. Architecture logicielle

```
 LoraTempSensor (émetteur)                       Lora WebServer (récepteur)
 ─────────────────────────                       ──────────────────────────
 setup()                                          setup()
  ├─ Heltec.begin (OLED, LoRa, série)              ├─ startOLED()
  ├─ LoRa.onReceive(onReceive)                     ├─ setupLoRa()  → onReceive
  ├─ I2C.begin(4, 15)                              ├─ connectWiFi() (WPA2 Entreprise)
  └─ new TemperatureSensor(&I2C)                   ├─ SPIFFS.begin()
                                                   ├─ server.on(...)  routes HTTP
 loop()                                           └─ server.begin(), NTP
  ├─ chaque 1000 ms :
  │    lecture BME280 → sendTemperatureData()     loop()
  └─ si newMessage : afficher (série + OLED)       ├─ si newMessage : decodeMessage()
                                                   │                  lastSensorMessageTime = millis()
 onReceive()  (interruption LoRa)                  └─ si newMessageOut ET 150 ≤ Δt ≤ 800 ms :
  └─ contrôle longueur + adresses                        sendMessage(0x2, "TemperatureAlarm :TT")
     → loraMessage, newMessage = true
                                                  onReceive()  (interruption LoRa)
                                                   └─ contrôle longueur + adresses
                                                      → loraMessage, newMessage = true

                                                  Route /setTemperatureAlarm  (requête HTTP)
                                                   └─ loraMessageOut = "TemperatureAlarm :TT"
                                                      newMessageOut = true
```

**Principe commun aux deux cartes** : les callbacks (`onReceive`, routes HTTP) font le **minimum** (copier le message, lever un drapeau). Le travail plus long (décodage, affichage, émission) est fait dans `loop()`. Cela évite de bloquer les interruptions et la pile réseau asynchrone.

| Drapeau | Carte | Signification |
|---|---|---|
| `newMessage` | les deux | une trame valide vient d'être reçue |
| `newMessageOut` | serveur | un seuil attend d'être envoyé au capteur |

## 6. Protocole de communication LoRa

### 6.1 Format de trame

La bibliothèque LoRa transmet des octets bruts. Nous ajoutons un **en-tête de 3 octets** (décrit dans `LoraTempSensor/src/Message format_.txt`) :

```
 ┌──────────────┬──────────────┬──────────────┬──────────────────────────┐
 │ destination  │    source    │   longueur   │   message (texte ASCII)  │
 │   1 octet    │   1 octet    │   1 octet    │      longueur octets     │
 └──────────────┴──────────────┴──────────────┴──────────────────────────┘
```

| Adresse | Équipement |
|---|---|
| `0x1` | Lora WebServer |
| `0x2` | LoraTempSensor |
| `0xFF` | diffusion (acceptée par les deux cartes) |

### 6.2 Messages

**Mesures (capteur → serveur)** : `température;humidité;pression`, deux décimales, en °C, % et hPa.

```
 0x01 0x02 0x13  "22.45;41.20;1013.25"
  │    │    │     └─ 19 caractères
  │    │    └─ longueur = 19 (0x13)
  │    └─ source : capteur
  └─ destination : serveur
```

**Seuil (serveur → capteur)** : `TemperatureAlarm :TT`, format imposé par la consigne.

```
 0x02 0x01 0x14  "TemperatureAlarm :25"
  │    │    │     └─ 20 caractères
  │    │    └─ longueur = 20 (0x14)
  │    └─ source : serveur
  └─ destination : capteur
```

### 6.3 Validation à la réception

Une trame est **ignorée** si :

1. la longueur annoncée ≠ nombre d'octets réellement reçus (trame tronquée ou corrompue) ;
2. la destination n'est ni l'adresse locale ni `0xFF` ;
3. la source n'est pas la carte attendue.

Cela protège le système contre les autres émetteurs LoRa présents dans la salle (plusieurs équipes travaillent sur la même bande).

### 6.4 Séquence typique

```
 Capteur (0x2)                         Serveur (0x1)                     Navigateur
     │  mesures "t;h;p"                     │                                 │
     │────────────────────────────────────▶│ decodeMessage()                 │
     │                                     │ lastSensorMessageTime = millis() │
     │                                     │◀──── GET /temperature (10 s) ───│
     │                                     │───── "22.45" ──────────────────▶│
     │                                     │                                 │
     │                                     │◀─ GET /setTemperatureAlarm ─────│ curseur → 25
     │                                     │   ?TemperatureMin=25            │
     │                                     │── 200 "Temperature alarm updated"▶│
     │                                     │ newMessageOut = true            │
     │  mesures "t;h;p"                     │                                 │
     │────────────────────────────────────▶│                                 │
     │         (attente 150 à 800 ms)       │                                 │
     │◀──────────── "TemperatureAlarm :25" ─│                                 │
     │ Série + OLED :                       │                                 │
     │ "TemperatureAlarm :25"               │                                 │
```

## 7. Explication détaillée du code : émetteur (`LoraTempSensor`)

### 7.1 Bibliothèque `Temperature` (`lib/Temperature/`)

Nous avons regroupé l'accès au BME280 dans une classe réutilisable, dans l'espace de noms `temp_sensor` :

```cpp
struct TemperatureData { float temperature; float humidity; float pressure; };

class TemperatureSensor {
  public:
    TemperatureSensor(TwoWire* i2c);          // initialise le BME280 sur le bus donné
    float getTemperature();                   // °C
    float getHumidity();                      // % HR
    float getPressure();                      // hPa
    void  getTemperatureData(TemperatureData* data);  // les trois d'un coup
};
```

- `setup()` appelle `bme.begin(0x77, I2C)`. Si le capteur ne répond pas, le programme s'arrête avec le message `Could not find a valid BME280 sensor`.
- Les lectures passent par l'interface `Adafruit_Sensor` (`getEvent()`), qui renvoie des valeurs déjà converties en unités physiques.

### 7.2 `setup()`

```cpp
Heltec.begin(true, true, true, true, LORA_BAND); // OLED, LoRa, série, PA_BOOST
LoRa.begin(LORA_BAND, true);
LoRa.onReceive(onReceive);   // callback appelé par l'interruption DIO0
LoRa.receive();              // mode réception continue
I2C.begin(SDA, SCL);         // TwoWire(1) sur GPIO 4 / 15
mySensor = new TemperatureSensor(&I2C);
```

### 7.3 `loop()`

```cpp
if (millis() - lastTempUpdate >= 1000) {     // toutes les secondes, sans delay() bloquant
    mySensor->getTemperatureData(&data);
    sendTemperatureData(data);               // "t;h;p" vers 0x1
    lastTempUpdate = millis();
}
if (newMessage) {                            // levé par onReceive()
    Serial.println(loraMessage);             // → "TemperatureAlarm :TT"
    updateDisplay();                         // affichage sur l'OLED
    newMessage = false;
}
```

### 7.4 `sendMessage()` : émission

```cpp
LoRa.beginPacket();
LoRa.write(dest);              // octet 1 : destination
LoRa.write(LORA_ADDRESS);      // octet 2 : source
LoRa.write(message.length());  // octet 3 : longueur
LoRa.print(message);           // charge utile
LoRa.endPacket();              // émission (bloquante jusqu'à la fin)
LoRa.receive();                // retour immédiat en réception
```

Le `LoRa.receive()` final est essentiel : sans lui, la carte resterait en mode veille après l'émission et ne recevrait jamais le seuil.

### 7.5 `onReceive()` : réception

Lit les 3 octets d'en-tête, puis le texte. Elle vérifie ensuite la longueur et les adresses (section 6.3) avant de copier le message et de lever `newMessage`.

## 8. Explication détaillée du code : récepteur / serveur web (`Lora WebServer`)

### 8.1 Initialisation

| Fonction | Rôle |
|---|---|
| `startOLED()` | réinitialise l'écran (GPIO 16), démarre le bus I2C, affiche « LORA SENDER » |
| `setupLoRa()` | `LoRa.begin(868E6)`, branche `onReceive`, passe en réception |
| `connectWiFi()` | connexion WPA2 Entreprise (section 13), affiche l'IP sur l'OLED |
| `SPIFFS.begin()` | monte le système de fichiers qui contient la page web |
| `server.on(...)` | déclare les routes HTTP |
| `timeClient.begin()` | client NTP (heure réseau) |

### 8.2 Routes HTTP

| Méthode | Route | Réponse |
|---|---|---|
| GET | `/` | `index.html` passé par `processor()` |
| GET | `/jquery-1.4.4.min.js`, `/smartslider.js` | `text/javascript` |
| GET | `/smartslider.css` | `text/css` |
| GET | `/gradient_red.jpg`, `/tracker_simple.png`, `/winter` | images |
| GET | `/temperature`, `/humidity`, `/pressure` | dernière mesure, texte brut |
| GET | `/rssi` | puissance du dernier paquet, en dBm |
| GET | `/timestamp` | horodatage du dernier paquet |
| GET | **`/setTemperatureAlarm?TemperatureMin=TT`** | **ajoutée par le groupe** : `200` si OK, `400` si le paramètre manque |

### 8.3 `processor()` : gabarits

Au premier chargement de la page, `ESPAsyncWebServer` remplace chaque `%VARIABLE%` d'`index.html` par la valeur que renvoie `processor()` : `%TEMPERATURE%`, `%HUMIDITY%`, `%PRESSURE%`, `%RSSI%`, `%TIMESTAMP%`.

### 8.4 `decodeMessage()`

```cpp
int temperatureIndex = loraMessage.indexOf(';');
int humidityIndex    = loraMessage.indexOf(';', temperatureIndex + 1);
if (temperatureIndex < 0 || humidityIndex < 0) return;   // message mal formé

temperatureData.temperature = loraMessage.substring(0, temperatureIndex).toFloat();
temperatureData.humidity    = loraMessage.substring(temperatureIndex + 1, humidityIndex).toFloat();
temperatureData.pressure    = loraMessage.substring(humidityIndex + 1).toFloat();

rssi = LoRa.packetRssi();   // puissance du paquet qui vient d'arriver
```

### 8.5 Route `/setTemperatureAlarm`

```cpp
server.on("/setTemperatureAlarm", HTTP_GET, [](AsyncWebServerRequest *request){
  if (request->hasParam(TEMPERATURE_MIN)) {                       // "TemperatureMin"
    int temperatureMin = request->getParam(TEMPERATURE_MIN)->value().toInt();
    loraMessageOut = "TemperatureAlarm :" + String(temperatureMin);  // format imposé
    newMessageOut  = true;                                         // à envoyer dans loop()
    request->send(200, "text/plain", "Temperature alarm updated");
  } else {
    request->send(400, "text/plain", "Missing temperature parameter");
  }
});
```

L'émission LoRa n'est **pas** faite dans la route : le serveur asynchrone tourne dans une autre tâche, et `LoRa.endPacket()` est bloquant. On lève seulement un drapeau.

### 8.6 `loop()` : synchronisation de l'envoi

C'est la partie la plus délicate du projet. Le capteur émet toutes les secondes, et LoRa est half-duplex. Si le serveur émet pendant que le capteur émet, le capteur n'entend rien.

```cpp
if (newMessage) {
  decodeMessage();
  lastSensorMessageTime = millis();   // le capteur vient de finir d'émettre
  newMessage = false;
}

if (newMessageOut && lastSensorMessageTime > 0 &&
    millis() - lastSensorMessageTime >= 150 &&
    millis() - lastSensorMessageTime <= 800) {
  sendMessage(LORA_SENS_ADDRESS, loraMessageOut);
  newMessageOut = false;
}
```

Chronogramme sur une période d'une seconde du capteur :

```
 temps (ms)   0        150                         800       1000
 capteur     [TX]─────── écoute ──────────────────────────────[TX]
 serveur      RX  ░░░░░ [═══ fenêtre d'envoi du seuil ═══] ░░░░  RX
                  trop tôt                                  trop tard
```

- **≥ 150 ms** : le capteur a terminé `endPacket()` et est revenu en `LoRa.receive()`.
- **≤ 800 ms** : on reste loin de son émission suivante (à ~1000 ms), même avec le temps d'antenne de notre propre trame.
- Si la fenêtre est ratée, le seuil reste en attente (`newMessageOut` reste vrai) et part après la mesure suivante.

Ce mécanisme ressemble aux **fenêtres de réception des équipements LoRaWAN de classe A**, qui n'écoutent que peu de temps après leur propre émission.

## 9. La page web

Fichiers dans `Lora WebServer/data/`, copiés dans le **SPIFFS** de l'ESP32 :

| Fichier | Rôle |
|---|---|
| `index.html` | structure, styles, scripts de rafraîchissement et du curseur |
| `jquery-1.4.4.min.js` | jQuery, nécessaire au plugin du curseur |
| `smartslider.js` / `smartslider.css` | plugin de curseur `strackbar` |
| `gradient_red.jpg`, `tracker*.png` | images du curseur |
| `winter.jpg` | fond de l'en-tête |

Comportement :

1. **Affichage des mesures** : température (°C), humidité (%), pression (hPa), RSSI (dBm) et dernier paquet reçu.
2. **Rafraîchissement** : toutes les **10 s**, `updateValues()` interroge `/temperature`, `/humidity`, `/pressure`, `/rssi` et `/timestamp` en AJAX (`XMLHttpRequest`) et met à jour la page sans la recharger.
3. **Curseur d'alarme** : initialisé à **20 °C**. À chaque relâchement, le callback `onTick3(value)` :
   - affiche « Niveau minimum Temperature (Celsius): *value* » ;
   - envoie `GET /setTemperatureAlarm?TemperatureMin=value` ;
   - écrit la réponse du serveur (ou le code d'erreur) dans la console du navigateur.

> 📷 **Captures d'écran** : ajoutez vos photos dans un dossier `docs/` et décommentez les lignes ci-dessous.
>
> <!-- ![Page web](docs/page-web.png) -->
> <!-- ![Montage matériel](docs/montage.jpg) -->
> <!-- ![Terminal série du capteur](docs/terminal-capteur.png) -->

## 10. Parcours complet d'un seuil d'alarme

```
 ① L'utilisateur déplace le curseur à 25
        │  smartslider.js → onTick3(25)
 ② Navigateur : GET /setTemperatureAlarm?TemperatureMin=25
        │  Wi-Fi
 ③ Serveur, route HTTP : loraMessageOut = "TemperatureAlarm :25", newMessageOut = true
        │  réponse 200 « Temperature alarm updated »
 ④ Serveur, loop() : attend la prochaine mesure du capteur, puis 150 à 800 ms
        │
 ⑤ sendMessage(0x2, ...) → trame [0x02][0x01][0x14]["TemperatureAlarm :25"]
        │  LoRa 868 MHz
 ⑥ Capteur, onReceive() : longueur OK, destination 0x2 OK, source 0x1 OK → newMessage
        │
 ⑦ Capteur, loop() : Serial « Received a new message: TemperatureAlarm :25 » + OLED
```

## 11. Bibliothèques utilisées

Toutes sont déclarées dans les `platformio.ini` et installées automatiquement.

| Bibliothèque | Version | Projet | Rôle |
|---|---|---|---|
| Plateforme `espressif32` | 6.6.0 | les deux | cœur Arduino pour ESP32 (ESP-IDF 4.4) |
| `heltecautomation/Heltec ESP32 Dev-Boards` | 1.1.2 | les deux | `Heltec.begin()`, OLED, pilote LoRa (`LoRa.*`) |
| `heltecautomation/ESP32_LoRaWAN` | 2.1.1 | les deux | dépendance radio de la carte Heltec |
| `adafruit/Adafruit BME280 Library` | ^2.2.2 | capteur | pilote du BME280 |
| `adafruit/Adafruit Unified Sensor` | ^1.1.13 | capteur | interface commune `Adafruit_Sensor` |
| `adafruit/Adafruit GFX Library` | 1.11.9 | serveur | primitives graphiques |
| `adafruit/Adafruit SSD1306` | 2.5.7 | serveur | pilote de l'OLED |
| `ESP32Async/ESPAsyncWebServer` | 3.6.0 | serveur | serveur HTTP asynchrone |
| `ESP32Async/AsyncTCP` | 3.3.2 | serveur | TCP asynchrone (dépendance du serveur web) |
| `arduino-libraries/NTPClient` | 3.2.1 | serveur | heure réseau |
| `SPIFFS`, `WiFi`, `esp_wpa2` | intégrées | serveur | système de fichiers, Wi-Fi, WPA2 Entreprise |

> La consigne recommande **Adafruit_BusIO 1.11.1 au maximum** en cas d'erreur de compilation liée à cette dépendance d'Adafruit.

## 12. Installation, compilation et téléversement

### 12.1 Prérequis

- [Visual Studio Code](https://code.visualstudio.com/) + extension **PlatformIO IDE** ;
- pilote USB-série **CP210x** (Silicon Labs) si la carte n'apparaît pas ;
- deux cartes Heltec WiFi LoRa 32 V2 **avec leurs antennes LoRa vissées** (n'émettez jamais sans antenne) ;
- un capteur BME280.

### 12.2 Récupérer le projet

```bash
git clone https://github.com/<votre-compte>/<nom-du-depot>.git
```

Ouvrez **séparément** chaque projet (`LoraTempSensor` et `Lora WebServer`) dans VS Code : chacun a son propre `platformio.ini`.

### 12.3 Émetteur : `LoraTempSensor`

1. Câbler le BME280 (section 4.3).
2. Dans `platformio.ini`, adapter `upload_port` / `monitor_port` (ex. `COM13` sous Windows, `/dev/cu.usbserial-XXXX` sous macOS), ou supprimer ces lignes pour la détection automatique.
3. PlatformIO → **Build**, puis **Upload**.
4. **Monitor** (115 200 bauds).

### 12.4 Récepteur : `Lora WebServer`

1. Renseigner les identifiants Wi-Fi **dans votre copie locale** (section 13).
2. Adapter `upload_port`.
3. **Build**, puis **Upload**.
4. **Upload Filesystem Image** (PlatformIO → *Project Tasks* → *Platform*) : copie `data/` dans le SPIFFS. À refaire après chaque modification de `data/`.
5. **Monitor** : noter l'adresse IP affichée (aussi visible sur l'OLED).
6. Ouvrir `http://<adresse-IP>` depuis un appareil connecté au même réseau.

### 12.5 Bande de fréquence

Les deux `main.cpp` utilisent `868E6`. En Amérique du Nord, remplacez par `915E6` (`LORA_BAND` côté capteur, `BAND` côté serveur), **sur les deux cartes**.

## 13. Configuration Wi-Fi (WPA2 Entreprise)

Le réseau de l'école utilise **WPA2 Entreprise (802.1X / PEAP)** : on s'authentifie avec un identifiant et un mot de passe personnels plutôt qu'avec une clé partagée.

Dans `Lora WebServer/src/main.cpp` :

```cpp
const char* ssid = "NOM_DU_WIFI_ECOLE";       // nom du réseau
#define EAP_IDENTITY "NUMERO_ETUDIANT"        // identité
#define EAP_USERNAME "NUMERO_ETUDIANT"        // nom d'utilisateur
#define EAP_PASSWORD "MOT_DE_PASSE_PORTAIL"   // mot de passe du portail étudiant
```

Code de connexion :

```cpp
WiFi.disconnect(true);                 // repart d'un état propre
WiFi.mode(WIFI_STA);                   // mode station (client)
esp_wifi_sta_wpa2_ent_set_identity((uint8_t*)EAP_IDENTITY, strlen(EAP_IDENTITY));
esp_wifi_sta_wpa2_ent_set_username((uint8_t*)EAP_USERNAME, strlen(EAP_USERNAME));
esp_wifi_sta_wpa2_ent_set_password((uint8_t*)EAP_PASSWORD, strlen(EAP_PASSWORD));
esp_wifi_sta_wpa2_ent_enable();        // active l'authentification 802.1X
WiFi.begin(ssid);                      // pas de mot de passe WPA2-PSK ici
```

Inclusions nécessaires : `#include "esp_wifi.h"` et `#include "esp_wpa2.h"`. Des avertissements *deprecated* peuvent apparaître à la compilation : ils sont sans conséquence avec la plateforme 6.6.0.

> ⚠️ **Sécurité : ce dépôt est public.** Ne committez **jamais** vos vrais identifiants. Remettez les valeurs génériques avant chaque `git commit`, et vérifiez avec `git diff` avant de pousser. Si un mot de passe a été poussé par erreur, **changez-le immédiatement** : il reste visible dans l'historique Git.

Pour un réseau domestique classique (WPA2-PSK), remplacez simplement le bloc par `WiFi.begin(ssid, password);`.

## 14. Structure du dépôt

```
.
├── README.md                         ← ce document
├── .gitignore                        ← exclut .pio/, .vscode/, .DS_Store, *.bak
│
├── LoraTempSensor/                   ← ÉMETTEUR
│   ├── platformio.ini                   configuration et bibliothèques
│   ├── lib/
│   │   └── Temperature/
│   │       ├── Temperature.h            déclaration de TemperatureSensor
│   │       └── Temperature.cpp          implémentation (BME280)
│   └── src/
│       ├── main.cpp                     boucle principale, LoRa
│       ├── images.h                     logo bitmap pour l'OLED
│       └── Message format_.txt          format de l'en-tête LoRa
│
└── Lora WebServer/                   ← RÉCEPTEUR + SERVEUR WEB
    ├── platformio.ini
    ├── src/
    │   └── main.cpp                     LoRa, Wi-Fi, routes HTTP, synchronisation
    └── data/                            contenu du SPIFFS
        ├── index.html
        ├── jquery-1.4.4.min.js
        ├── smartslider.js
        ├── smartslider.css
        ├── winter.jpg
        ├── gradient_red.jpg
        └── tracker.png, tracker_black.png, tracker_simple.png
```

Les dossiers `include/`, `lib/` et `test/` contenant seulement un `README` sont des gabarits PlatformIO.

## 15. Historique du travail réalisé

Le professeur a fourni une **version étudiante** incomplète, adaptée aux cartes Heltec. Voici ce que nous avons fait, dans l'ordre.

### Étape 1 : mise en place de l'environnement

- Installation de PlatformIO et compilation des deux projets fournis.
- **Plateforme figée** à `espressif32@6.6.0` et **versions exactes** des bibliothèques du serveur (ESPAsyncWebServer 3.6.0, AsyncTCP 3.3.2…) pour une compilation reproductible. Retrait de `ESPAsync_WiFiManager`, inutilisée.
- Configuration des ports série (`COM11` serveur, `COM13` capteur).

### Étape 2 : corrections côté serveur (réception des mesures)

| Problème dans la version fournie | Conséquence | Correction |
|---|---|---|
| `decodeMessage()` cherchait **trois** `;` alors que `t;h;p` n'en contient que **deux** | pression mal extraite | recherche de deux séparateurs ; la pression est le reste de la chaîne ; message mal formé rejeté |
| `rssi = LoRa.packetRssi()` lu **après** l'affichage | RSSI du paquet précédent affiché | lecture avant l'affichage |
| filtrage d'adresse en commentaire dans `onReceive()` | n'importe quelle trame LoRa acceptée | filtrage réactivé : destination `0x1`/`0xFF` **et** source `0x2` |

### Étape 3 : corrections côté capteur

- Vérification de la **longueur** réactivée.
- Filtrage d'adresse réactivé : destination `0x2`/`0xFF` **et** source `0x1`.
- Envoi périodique des mesures conservé.

### Étape 4 : envoi du seuil d'alarme (exigence principale)

- **Page web** : `onTick3()` envoie la valeur du curseur à `/setTemperatureAlarm` et journalise la réponse.
- **Serveur** : nouvelle route `/setTemperatureAlarm` qui construit `TemperatureAlarm :TT` et lève `newMessageOut`.

### Étape 5 : synchronisation radio

Lors des premiers essais, le capteur ne recevait le seuil **que si son envoi périodique était désactivé** : les émissions se chevauchaient (half-duplex). Nous avons ajouté `lastSensorMessageTime` et la fenêtre d'envoi **150–800 ms** (section 8.6), validée par nos essais.

### Étape 6 : finitions avant publication

- Champ `temperature` ajouté à la structure `TemperatureData` du serveur (il manquait, ce qui empêchait la compilation).
- Balise `RRSI` → `RSSI` dans `processor()` : le RSSI s'affiche dès le chargement.
- Suppression d'un `alert("changed")` (événement `DOMSubtreeModified`) qui pouvait ouvrir une fenêtre à chaque mouvement du curseur.
- Passage en **WPA2 Entreprise** pour le Wi-Fi de l'école ; anciens identifiants retirés du code.
- Rédaction de ce README et du `.gitignore`.

## 16. Tests et démonstration

| # | Test | Résultat attendu |
|---|---|---|
| T1 | Démarrer le capteur, ouvrir le moniteur | `Reading sensor data...` chaque seconde |
| T2 | Démarrer le serveur | IP affichée sur l'OLED et dans le moniteur |
| T3 | Réception des mesures | `New message: 22.45;41.20;1013.25` + valeurs décodées + RSSI |
| T4 | Ouvrir la page web | mesures affichées, mises à jour toutes les 10 s |
| T5 | Déplacer le curseur à 25 | console du navigateur : `Seuil transmis : 25` |
| T6 | Moniteur du serveur | `Nouveau seuil d'alarme : TemperatureAlarm :25`, puis `Sending Min Temp update...` et `Downlink: TemperatureAlarm :25` |
| T7 | Moniteur du capteur | `Message received`, puis `Received a new message: TemperatureAlarm :25` ; OLED mise à jour |
| T8 | Mesures après T7 | le capteur continue à envoyer chaque seconde |
| T9 | Trame d'une autre équipe | ignorée (adresse source différente) |

## 17. Dépannage

| Symptôme | Cause probable | Solution |
|---|---|---|
| `Could not find a valid BME280 sensor` | câblage, adresse | vérifier SDA = 4, SCL = 15, 3,3 V ; certains modules sont en `0x76` |
| Le serveur affiche des points `.....` sans fin | identifiants ou SSID incorrects, réseau hors de portée | vérifier la section 13 ; tester avec un partage de connexion WPA2-PSK |
| Page web vide ou erreur 500 | SPIFFS non téléversé | **Upload Filesystem Image** |
| Rien n'est reçu par LoRa | bande différente, antenne absente | même `BAND` sur les deux cartes ; antennes vissées |
| Le capteur ne reçoit jamais le seuil | collision avec ses propres émissions | vérifier la fenêtre 150–800 ms et que le serveur reçoit bien les mesures |
| `has no member named 'temperature'` | ancienne version du struct | `float temperature;` doit figurer dans `TemperatureData` |
| Erreur de compilation Adafruit BusIO | version incompatible | utiliser Adafruit_BusIO ≤ 1.11.1 |
| Port série introuvable | pilote, câble de charge seulement | installer le pilote CP210x ; essayer un autre câble USB |

## 18. Limites et améliorations possibles

**Limites actuelles**

- `getTimeStamp()` (NTP) n'est pas appelé : « Dernier paquet reçu » reste vide (non exigé).
- Le capteur **affiche** le seuil mais ne le **compare** pas encore à la température mesurée.
- **Pas d'accusé de réception** : si la trame de seuil est perdue, il faut déplacer le curseur de nouveau.
- Les trames ne sont **pas chiffrées** : n'importe quel récepteur LoRa à portée peut les lire.

**Pistes d'amélioration**

1. Alarme locale sur le capteur (LED, buzzer, message OLED) quand la température passe sous le seuil.
2. Accusé de réception (`ACK`) et réémission automatique.
3. Sauvegarde du seuil en mémoire non volatile (`Preferences`) pour le conserver après un redémarrage.
4. Mot de synchronisation privé (`LoRa.setSyncWord(0xF3)`) pour isoler notre réseau des autres équipes.
5. Mise à jour en temps réel de la page via *Server-Sent Events* ou WebSocket au lieu du rafraîchissement de 10 s.
6. Historique et graphique des mesures sur la page web.
7. Identifiants Wi-Fi dans un fichier `secrets.h` ignoré par Git.

## 19. Crédits et références

- **Consigne et code de départ** : Dany Lapointe, P.Eng., M. Sc., cours *Projets de systèmes embarqués*.
- **Code d'origine du serveur** : Rui Santos, [Random Nerd Tutorials](https://randomnerdtutorials.com/esp32-lora-sensor-web-server/) (l'avis de copyright est conservé dans `main.cpp`).
- **Réalisation, corrections et documentation** : notre équipe (à compléter : noms des membres).

Références :

- [ESP32 LoRa Sensor Web Server](https://randomnerdtutorials.com/esp32-lora-sensor-web-server/)
- [ESP32 LoRa RFM95 Transceiver](https://randomnerdtutorials.com/esp32-lora-rfm95-transceiver-arduino-ide/)
- [Semtech : LoRa et LoRaWAN](https://lora-developers.semtech.com/documentation/tech-papers-and-guides/lora-and-lorawan/)
- [Documentation PlatformIO](https://docs.platformio.org/)
- [ESPAsyncWebServer](https://github.com/ESP32Async/ESPAsyncWebServer)
- [Adafruit BME280 Library](https://github.com/adafruit/Adafruit_BME280_Library)
