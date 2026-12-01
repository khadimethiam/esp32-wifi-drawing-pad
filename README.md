# ESP32 WiFi Drawing Pad

**Dessine en temps réel sur un écran OLED, depuis ton téléphone, sans app ni internet — juste un ESP32.**

L'ESP32 crée son propre point d'accès WiFi et héberge une mini-application web de dessin. Tout ce que tu traces avec ton doigt sur l'écran de ton téléphone est reproduit en direct sur un écran OLED 128x64, pixel par pixel, via WebSocket.

![démo](assets/demo.gif)
*(GIF de démo à venir)*

---

## Fonctionnalités

- 🎨 **Dessin temps réel via WebSocket** avec *batching* de pixels (les traits sont regroupés par paquets de 50 ms côté navigateur avant envoi, pour rester fluide sans saturer le WiFi)
- 🌐 **Interface web servie directement par l'ESP32** — aucune app à installer, aucun serveur externe : l'ESP32 crée son propre réseau WiFi et sert la page HTML/CSS/JS depuis sa mémoire flash
- 🖥️ **Affichage OLED SSD1306** (128x64, I2C) comme zone de dessin miroir du canvas du téléphone
- 📟 **Écran LCD de statut** (20x4, I2C) affichant l'IP, le nombre de clients connectés et le nombre de points dessinés
- ✏️ Outils crayon / gomme, taille de pinceau réglable, bouton "Effacer tout"
- 🔁 Reconnexion WebSocket automatique en cas de coupure

---

## Matériel

| Composant | Rôle |
|---|---|
| ESP32 (Dev Module) | Contrôleur, serveur web + WebSocket, point d'accès WiFi |
| Écran OLED SSD1306 128x64 (I2C) | Zone de dessin |
| Écran LCD J204 20x4 (I2C) | Affichage de statut |

Détails du câblage et des adresses I2C : [hardware/composants.md](hardware/composants.md)

---

## Installation

### 1. Arduino IDE

- Installe l'[Arduino IDE](https://www.arduino.cc/en/software) (2.x recommandé)
- Ajoute le support des cartes ESP32 via le Gestionnaire de cartes (`https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json` dans les URLs de gestionnaire de cartes supplémentaires)
- Sélectionne ta carte : **ESP32 Dev Module**

### 2. Librairies (Gestionnaire de bibliothèques)

| Librairie | Rôle |
|---|---|
| `Adafruit GFX Library` | Moteur graphique générique (formes, pixels) |
| `Adafruit SSD1306` | Pilote de l'écran OLED |
| `LiquidCrystal_I2C` (Frank de Brabander) | Pilote de l'écran LCD via son backpack I2C |
| `ESPAsyncWebServer` + `AsyncTCP` | Serveur web + WebSocket asynchrones (versions ESP32Async compatibles core ESP32 3.x) |
| `Wire`, `WiFi` | Inclus avec le core ESP32, pas d'installation nécessaire |

### 3. Flasher le firmware

- Ouvre [`firmware/esp32_drawpad_v3_commente.ino`](firmware/esp32_drawpad_v3_commente.ino)
- Câble l'ESP32 en USB, sélectionne le bon port, téléverse
- Ouvre le moniteur série (115200 bauds) pour vérifier l'IP de l'Access Point (par défaut `192.168.4.1`)

### 4. Se connecter

- Depuis ton téléphone ou ton PC, connecte-toi au réseau WiFi **`BAMBAIOT`** (mot de passe : `123456789`)
- Ouvre `http://192.168.4.1` dans un navigateur
- Dessine — les traits apparaissent en direct sur l'écran OLED

> ⚠️ Pense à changer `AP_SSID` / `AP_PASS` dans le sketch avant un usage public.

---

## Comment ça marche

**1. L'ESP32 est son propre point d'accès WiFi.** Pas besoin de box ni de réseau existant : `WiFi.softAP(...)` crée un réseau autonome, ce qui rend le projet utilisable n'importe où (démo, atelier, salon).

**2. Pourquoi WebSocket et pas du HTTP classique ?** Le HTTP classique, c'est une requête puis une réponse, et la connexion se referme. Pour du dessin "live", il faut un canal qui reste ouvert en permanence et où les deux côtés peuvent s'envoyer des données à tout moment — exactement ce que fait un WebSocket.

**3. Le batching de pixels, cœur de l'optimisation.** Envoyer un message WebSocket à chaque pixel dessiné saturerait vite le WiFi et ferait décrocher la connexion. À la place, le navigateur empile les pixels dans une file et un timer envoie tout le paquet accumulé toutes les 50 ms, en un seul message JSON. Côté ESP32, un seul rafraîchissement d'écran (`oled.display()`) traite tout le paquet d'un coup.

**4. Le LCD de statut est mis à jour séparément.** Écrire sur un écran LCD I2C est relativement lent : le faire à chaque paquet WebSocket ralentirait le dessin. Un simple drapeau (`lcdDirty`) signale qu'une mise à jour est nécessaire, et la boucle principale (`loop()`) l'applique au maximum toutes les 500 ms.

Plus de détails techniques : [docs/architecture.md](docs/architecture.md)

---

## Structure du projet

```
esp32-wifi-drawing-pad/
├── firmware/     # Sketch Arduino (.ino) — le code qui tourne sur l'ESP32
├── hardware/     # Liste des composants et câblage
├── docs/         # Architecture et fonctionnement détaillé
└── assets/       # GIF de démo, captures d'écran
```

---

## À propos

Projet réalisé par **Bamba IoT** — développement web & IoT au Sénégal.

- 🌐 Site : [bambaiot.com](https://bambaiot.com)
- 💼 LinkedIn : [khadimemthiam](https://www.linkedin.com/in/khadimemthiam/)
- 📸 Instagram : [@bamba.iot](https://www.instagram.com/bamba.iot)
- ▶️ YouTube : [@bamba-iot](https://www.youtube.com/@bamba-iot)
- 🐙 GitHub : [khadimethiam](https://github.com/khadimethiam)

## Licence

Ce projet est sous licence MIT — voir [LICENSE](LICENSE).
