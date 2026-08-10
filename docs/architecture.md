# Architecture

## Vue d'ensemble

```
Téléphone / PC (navigateur)          ESP32 (Access Point WiFi)
┌───────────────────────┐            ┌───────────────────────────┐
│  Canvas HTML 128x64    │  HTTP GET  │  AsyncWebServer :80        │
│  (dessin tactile/souris)│ ─────────▶│  → sert la page HTML/CSS/JS│
│                        │            │                            │
│  File d'attente pixels │ WebSocket  │  AsyncWebSocket /ws        │
│  vidée toutes les 50ms │ ─────────▶│  → parse les paquets        │
│                        │            │  → dessine sur l'OLED       │
└───────────────────────┘            │  → met à jour le LCD        │
                                      └───────────────────────────┘
```

## Pourquoi un Access Point plutôt qu'une connexion au WiFi domestique ?

L'ESP32 crée son propre réseau (`WiFi.softAP`) au lieu de se connecter à une box existante. Avantage : aucune configuration réseau nécessaire, ça fonctionne partout (démo, salon, atelier) sans dépendre d'un routeur tiers. Le téléphone se connecte directement au réseau `BAMBAIOT` et ouvre `http://192.168.4.1`.

## Pourquoi WebSocket plutôt que HTTP classique ?

Le HTTP classique fonctionne en requête/réponse : une connexion s'ouvre, une réponse arrive, la connexion se ferme. Pour du dessin en temps réel, il faut un canal bidirectionnel qui reste ouvert en permanence. C'est le rôle du WebSocket : une seule connexion persistante sur laquelle les pixels sont poussés en continu.

## Le batching de pixels : le cœur de l'optimisation

Envoyer un message WebSocket à *chaque pixel* dessiné sature très vite le WiFi et fait décrocher la connexion (des dizaines de messages par seconde pendant un simple trait). La solution :

1. Chaque pixel dessiné côté navigateur est empilé dans une file (`queue`), pas envoyé immédiatement.
2. Toutes les **50 ms**, un timer JavaScript vide la file et envoie tous les pixels accumulés en **un seul message JSON** : `{"c":"b","p":[[x,y,taille,valeur], ...]}`.
3. Côté ESP32, ce paquet est parsé et tous les pixels sont dessinés sur l'OLED, puis **un seul** `oled.display()` rafraîchit l'écran pour tout le paquet.

Résultat : le trafic WebSocket reste fluide même en dessinant vite, et l'OLED (dont le rafraîchissement est relativement lent) n'est sollicité qu'une fois par paquet plutôt qu'une fois par pixel.

## Séparation OLED / LCD dans le code

Le rafraîchissement du LCD de statut (IP, nombre de clients, points dessinés) est fait dans `loop()`, jamais dans le callback WebSocket (`onWsEvent`). Écrire sur un LCD I2C est relativement lent (~ms) ; le faire à chaque paquet de dessin ralentirait la réception WebSocket et casserait la fluidité du trait. Un simple drapeau (`lcdDirty`) signale qu'une mise à jour est nécessaire, et `loop()` l'applique au maximum toutes les 500 ms.

## Format du protocole WebSocket

| Message | Sens | Effet |
|---|---|---|
| `{"c":"b","p":[[x,y,s,v], ...]}` | Navigateur → ESP32 | Dessine un lot de pixels : x, y (coordonnées 0-127 / 0-63), s (taille du pinceau), v (1 = allumé, 0 = effacé) |
| `{"c":"clr"}` | Navigateur → ESP32 | Efface tout l'écran OLED et remet le compteur de points à zéro |
