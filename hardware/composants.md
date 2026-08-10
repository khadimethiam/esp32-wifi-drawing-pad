# Matériel

| Composant | Rôle | Notes |
|---|---|---|
| ESP32 (Dev Module) | Contrôleur principal, serveur web + WebSocket, point d'accès WiFi | N'importe quelle carte ESP32 générique fonctionne |
| Écran OLED SSD1306 128x64 (I2C) | Zone de dessin — reproduit le canvas dessiné sur le téléphone | Adresse I2C par défaut `0x3C` (certains modules : `0x3D`) |
| Écran LCD J204 20x4 (I2C, backpack PCF8574) | Affichage de statut (IP, clients connectés, points dessinés) | Adresse I2C par défaut `0x27` (parfois `0x3F`) |
| Câbles Dupont | Câblage I2C | — |
| Alimentation USB 5V | Alimentation de l'ESP32 | Via câble USB classique |

## Câblage I2C

Les deux écrans partagent le même bus I2C :

| ESP32 | OLED SSD1306 | LCD J204 |
|---|---|---|
| GPIO21 (SDA) | SDA | SDA |
| GPIO22 (SCL) | SCL | SCL |
| 3V3 / 5V | VCC | VCC |
| GND | GND | GND |

> Le LCD J204 fonctionne généralement mieux en 5V, l'OLED SSD1306 en 3V3 — vérifie les specs de tes modules exacts.

## Vérifier l'adresse I2C

Si un écran reste vide/noir, utilise un sketch de scan I2C (`Wire.h` + boucle sur les adresses 0x01–0x7F) pour retrouver l'adresse exacte de tes modules et ajuster `OLED_ADDR` / `LCD_ADDR` dans le firmware.
