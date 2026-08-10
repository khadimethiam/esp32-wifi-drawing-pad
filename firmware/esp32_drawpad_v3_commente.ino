/*
 * ============================================================================
 *  BAMBA IoT - DrawPad WiFi temps reel  (V3 commentee)
 *  ----------------------------------------------------------------------------
 *  MATERIEL :
 *    - ESP32 (Dev Module)
 *    - Ecran OLED SSD1306 128x64 en I2C  (zone de dessin)
 *    - Ecran LCD J204 (20x4) en I2C       (affichage de statut)
 *
 *  PRINCIPE :
 *    L'ESP32 cree son PROPRE reseau WiFi (mode Access Point / softAP).
 *    Le telephone se connecte a ce reseau, ouvre http://192.168.4.1,
 *    et dessine sur un canvas. Chaque trait est envoye a l'ESP32 via
 *    WebSocket (temps reel), qui reproduit le dessin sur l'OLED.
 *
 *  POURQUOI WEBSOCKET ET PAS HTTP CLASSIQUE ?
 *    Le HTTP classique = 1 requete -> 1 reponse, puis la connexion se ferme.
 *    Pour du dessin "live", il faut un canal qui reste ouvert en permanence
 *    et ou les deux cotes peuvent s'envoyer des donnees a tout moment.
 *    C'est exactement le role du WebSocket.
 *
 *  LIBRAIRIES A INSTALLER (Gestionnaire de bibliotheques) :
 *    - Adafruit GFX Library
 *    - Adafruit SSD1306
 *    - LiquidCrystal_I2C  (Frank de Brabander)
 *    - ESPAsyncWebServer + AsyncTCP (versions ESP32Async compatibles core 3.x)
 * ============================================================================
 */

// ------------------------- INCLUSION DES LIBRAIRIES -------------------------
#include <Wire.h>                 // Bus I2C (communication avec OLED + LCD)
#include <Adafruit_GFX.h>         // Moteur graphique generique (formes, pixels)
#include <Adafruit_SSD1306.h>     // Pilote specifique de l'ecran OLED
#include <LiquidCrystal_I2C.h>    // Pilote de l'ecran LCD via son backpack I2C
#include <WiFi.h>                 // Pile WiFi de l'ESP32
#include <ESPAsyncWebServer.h>    // Serveur web + WebSocket asynchrones

// ----------------------------- ECRAN OLED ----------------------------------
// Adresse I2C de l'OLED (0x3C par defaut sur la plupart des modules 0.96").
#define OLED_ADDR 0x3C
// Objet OLED : 128 pixels de large, 64 de haut, sur le bus "Wire", sans broche RESET (-1).
Adafruit_SSD1306 oled(128, 64, &Wire, -1);

// ----------------------------- ECRAN LCD -----------------------------------
// Adresse I2C du LCD. Si l'ecran reste vide/noir, essaie 0x3F a la place.
#define LCD_ADDR 0x27
// Objet LCD : adresse, 20 colonnes, 4 lignes.
LiquidCrystal_I2C lcd(LCD_ADDR, 20, 4);

// --------------------------- PARAMETRES WIFI --------------------------------
// IMPORTANT : ce sont les identifiants du reseau que l'ESP32 VA CREER.
// Le nom doit etre UNIQUE (different de ta box maison), sinon le telephone
// risque de se connecter a la mauvaise "box".
const char* AP_SSID = "BAMBAIOT";       // nom du reseau cree par l'ESP32
const char* AP_PASS = "123456789";      // mot de passe (minimum 8 caracteres)

// --------------------------- OBJETS SERVEUR ---------------------------------
AsyncWebServer server(80);   // serveur HTTP sur le port 80 (sert la page web)
AsyncWebSocket  ws("/ws");   // WebSocket accessible a l'URL ws://192.168.4.1/ws

// --------------------------- VARIABLES D'ETAT -------------------------------
uint32_t pointCount = 0;       // nombre total de pixels dessines (compteur LCD)
uint8_t  clients    = 0;       // nombre de clients WebSocket connectes
bool     lcdDirty   = false;   // "true" = le LCD doit etre rafraichi
                               // (on met a jour le LCD dans loop(), PAS dans le
                               //  callback WebSocket, pour ne pas le ralentir)

// ============================================================================
//  PAGE WEB (HTML + CSS + JavaScript)
//  ----------------------------------------------------------------------------
//  Stockee en PROGMEM = dans la memoire flash, pas dans la RAM (on economise
//  la RAM). Le R"HTML( ... )HTML" est un "raw string" : on peut ecrire du HTML
//  sur plusieurs lignes sans avoir a echapper les guillemets.
// ============================================================================
const char PAGE[] PROGMEM = R"HTML(
<!DOCTYPE html><html lang="fr"><head>
<meta charset="UTF-8">
<!-- empeche le zoom et adapte a la largeur de l'ecran du telephone -->
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>Bamba IoT DrawPad</title>
<style>
/* reset de base + desactivation du surlignage bleu au tap sur mobile */
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;background:#0d1117;color:#e6edf3;font-family:system-ui,sans-serif;
display:flex;flex-direction:column;align-items:center;padding:10px;gap:10px}
h1{font-size:16px;margin:4px 0;color:#58a6ff}
#status{font-size:12px;color:#8b949e}
/* le canvas fait 128x64 en interne mais s'affiche plus grand (max 512px).
   aspect-ratio garde la proportion 2:1 ; image-rendering:pixelated garde
   les pixels nets (pas de flou) quand on agrandit. */
#pad{background:#000;border:2px solid #30363d;border-radius:8px;
width:100%;max-width:512px;aspect-ratio:128/64;touch-action:none;
image-rendering:pixelated;cursor:crosshair}
.row{display:flex;gap:8px;flex-wrap:wrap;justify-content:center;width:100%;max-width:512px}
button{flex:1;min-width:70px;padding:12px;border:none;border-radius:8px;
background:#21262d;color:#e6edf3;font-size:14px;font-weight:600}
button.on{background:#1f6feb;color:#fff}       /* outil actif = bleu */
button.clear{background:#da3633}                /* bouton effacer = rouge */
.size{display:flex;align-items:center;gap:8px;width:100%;max-width:512px;font-size:13px}
input[type=range]{flex:1}
</style></head><body>
<h1>Bamba IoT - DrawPad</h1>
<div id="status">Connexion...</div>
<!-- la zone de dessin : 128x64 pixels, exactement comme l'OLED -->
<canvas id="pad" width="128" height="64"></canvas>
<div class="row">
<button id="bPen" class="on" onclick="setTool('pen')">Crayon</button>
<button id="bEraser" onclick="setTool('eraser')">Gomme</button>
<button class="clear" onclick="clearAll()">Effacer tout</button>
</div>
<div class="size">
<span>Taille</span>
<input id="size" type="range" min="1" max="6" value="2" oninput="szl.textContent=this.value">
<span id="szl">2</span>
</div>
<script>
// --- recuperation du canvas et de son contexte de dessin 2D ---
const cv=document.getElementById('pad'),ct=cv.getContext('2d');
ct.fillStyle='#000';ct.fillRect(0,0,128,64);   // fond noir au depart
let tool='pen',drawing=false,px=0,py=0;          // outil courant, etat, dernier point
const st=document.getElementById('status');
const sz=()=>+document.getElementById('size').value;   // taille du pinceau

// ===========================================================================
//  FILE D'ATTENTE (le coeur de l'optimisation anti-lenteur)
//  ---------------------------------------------------------------------------
//  Au lieu d'envoyer un message WebSocket a CHAQUE pixel (ce qui saturait le
//  WiFi et coupait la connexion), on EMPILE les pixels dans "queue", et un
//  timer envoie tout le paquet d'un coup toutes les 50 ms.
// ===========================================================================
let queue=[];
let ws,reconnect;

// --- connexion WebSocket avec reconnexion automatique propre ---
function connect(){
  ws=new WebSocket('ws://'+location.host+'/ws');
  ws.onopen =()=>{st.textContent='Connecte';};
  ws.onclose=()=>{st.textContent='Reconnexion...';clearTimeout(reconnect);reconnect=setTimeout(connect,1500);};
  ws.onerror=()=>{};   // IMPORTANT : on ne ferme PAS ici, sinon boucle deco/reco
}
connect();

// --- toutes les 50ms : si la file contient des pixels, on les envoie ---
setInterval(()=>{
  if(ws&&ws.readyState===1&&queue.length){
    ws.send(JSON.stringify({c:'b',p:queue}));   // c:'b' = batch (paquet)
    queue=[];                                    // on vide la file
  }
},50);

// --- changement d'outil (crayon / gomme) ---
function setTool(t){
  tool=t;
  document.getElementById('bPen').className   = t==='pen'   ?'on':'';
  document.getElementById('bEraser').className= t==='eraser'?'on':'';
}

// --- bouton "Effacer tout" ---
function clearAll(){
  ct.fillStyle='#000';ct.fillRect(0,0,128,64);   // efface le canvas du tel
  queue=[];                                        // vide la file en attente
  if(ws&&ws.readyState===1) ws.send(JSON.stringify({c:'clr'})); // ordre a l'ESP32
}

// --- convertit la position du doigt/souris en coordonnees 0..127 / 0..63 ---
function pos(e){
  const r=cv.getBoundingClientRect();
  const t=e.touches?e.touches[0]:e;     // gere tactile ET souris
  return {x:Math.floor((t.clientX-r.left)/r.width*128),
          y:Math.floor((t.clientY-r.top )/r.height*64)};
}

// --- dessine un point sur le canvas ET l'ajoute a la file d'envoi ---
function paint(x,y){
  const v = tool==='pen' ? 1 : 0;       // 1 = allumer (blanc), 0 = effacer (noir)
  ct.fillStyle = v ? '#fff' : '#000';
  const s=sz();
  ct.fillRect(x,y,s,s);
  queue.push([x,y,s,v]);                // [x, y, taille, valeur] -> file d'attente
}

// --- debut du trait (clic ou doigt pose) ---
function start(e){e.preventDefault();drawing=true;const p=pos(e);px=p.x;py=p.y;paint(px,py);}

// --- pendant le trait : interpolation entre l'ancien et le nouveau point ---
//     (sinon, en bougeant vite, on aurait des pointilles au lieu d'un trait plein)
function move(e){
  if(!drawing)return;e.preventDefault();
  const p=pos(e);
  const dx=Math.abs(p.x-px),dy=Math.abs(p.y-py),steps=Math.max(dx,dy);
  for(let i=0;i<=steps;i++){
    paint(Math.round(px+(p.x-px)*i/(steps||1)),
          Math.round(py+(p.y-py)*i/(steps||1)));
  }
  px=p.x;py=p.y;
}

// --- fin du trait (relachement) ---
function end(){drawing=false;}

// --- branchement des evenements souris (PC) et tactile (telephone) ---
cv.addEventListener('mousedown',start);cv.addEventListener('mousemove',move);
window.addEventListener('mouseup',end);
cv.addEventListener('touchstart',start,{passive:false});
cv.addEventListener('touchmove',move,{passive:false});
cv.addEventListener('touchend',end);
</script></body></html>
)HTML";

// ============================================================================
//  AFFICHAGE DU STATUT SUR LE LCD
// ============================================================================
void updateLCD(){
  lcd.clear();
  lcd.setCursor(0,0); lcd.print("BAMBA IoT DrawPad");
  lcd.setCursor(0,1); lcd.print("IP:"); lcd.print(WiFi.softAPIP());   // 192.168.4.1
  lcd.setCursor(0,2); lcd.print("Clients: "); lcd.print(clients);     // appareils connectes
  lcd.setCursor(0,3); lcd.print("Points: ");  lcd.print(pointCount);  // total pixels dessines
}

// ============================================================================
//  RECEPTION DES EVENEMENTS WEBSOCKET
//  ----------------------------------------------------------------------------
//  Cette fonction est appelee automatiquement a chaque evenement WebSocket :
//  connexion, deconnexion, ou reception de donnees.
// ============================================================================
void onWsEvent(AsyncWebSocket* s, AsyncWebSocketClient* c,
               AwsEventType type, void* arg, uint8_t* data, size_t len){

  // --- un nouveau client se connecte ---
  if(type==WS_EVT_CONNECT){ clients++; lcdDirty=true; }

  // --- un client se deconnecte ---
  else if(type==WS_EVT_DISCONNECT){ if(clients)clients--; lcdDirty=true; }

  // --- on recoit des donnees (un paquet de dessin ou un ordre d'effacement) ---
  else if(type==WS_EVT_DATA){
    AwsFrameInfo* info=(AwsFrameInfo*)arg;
    // on ne traite que les messages texte complets (non fragmentes)
    if(info->final && info->index==0 && info->len==len && info->opcode==WS_TEXT){
      data[len]=0;                 // termine la chaine par un zero
      String msg=(char*)data;      // convertit en String pour analyse

      // ---- ORDRE "EFFACER TOUT" : {"c":"clr"} ----
      if(msg.indexOf("\"clr\"")>=0){
        oled.clearDisplay(); oled.display();   // efface l'OLED
        pointCount=0; lcdDirty=true; return;
      }

      // ---- PAQUET DE PIXELS : {"c":"b","p":[[x,y,s,v],[x,y,s,v],...]} ----
      // On cherche le tableau "p" puis on lit chaque sous-tableau [x,y,s,v].
      int idx=msg.indexOf('[', msg.indexOf("\"p\""));   // position du tableau p
      int n=0;                                           // compteur de pixels traites
      while(idx>=0){
        int open=msg.indexOf('[', idx+1);    // ouverture d'un [x,y,s,v]
        if(open<0) break;
        int close=msg.indexOf(']', open);    // fermeture de ce sous-tableau
        if(close<0) break;
        String sub=msg.substring(open+1, close);   // contenu "x,y,s,v"

        // on decoupe sur les virgules pour extraire les 4 valeurs
        int a=sub.indexOf(','), b=sub.indexOf(',',a+1), d=sub.indexOf(',',b+1);
        if(a>0&&b>0&&d>0){
          int x =sub.substring(0,a).toInt();
          int y =sub.substring(a+1,b).toInt();
          int sz=sub.substring(b+1,d).toInt();
          int v =sub.substring(d+1).toInt();
          if(sz<1)sz=1;
          // dessine un carre de cote "sz" (taille du pinceau)
          for(int i=0;i<sz;i++)for(int j=0;j<sz;j++)
            oled.drawPixel(x+i,y+j,v?SSD1306_WHITE:SSD1306_BLACK);
          pointCount++; n++;
        }
        idx=close;
        // s'il n'y a plus de sous-tableau, on sort de la boucle
        if(msg.indexOf('[', close)<0 || msg.indexOf(']', close+1)<0) break;
      }

      // UN SEUL rafraichissement d'ecran pour TOUT le paquet (= rapide)
      if(n>0){ oled.display(); lcdDirty=true; }
    }
  }
}

// ============================================================================
//  SETUP : execute une seule fois au demarrage
// ============================================================================
void setup(){
  Serial.begin(115200);        // pour les messages de debug
  Wire.begin(21,22);           // initialise l'I2C : SDA=GPIO21, SCL=GPIO22

  // --- initialisation de l'OLED ---
  if(!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) Serial.println("OLED introuvable!");
  oled.clearDisplay();
  oled.display();              // demarrage ECRAN VIDE (aucun texte fige)

  // --- initialisation du LCD ---
  lcd.init(); lcd.backlight();

  // --- creation du reseau WiFi de l'ESP32 ---
  WiFi.softAP(AP_SSID, AP_PASS, 6);   // 6 = canal WiFi (evite les canaux satures)
  WiFi.setSleep(false);                // desactive la veille WiFi -> connexion stable
  Serial.print("AP IP: "); Serial.println(WiFi.softAPIP());   // affiche 192.168.4.1
  updateLCD();

  // --- route HTTP : quand on ouvre "/", on envoie la page web ---
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* req){
    // beginResponse_P envoie la page PROGMEM en flux (plus fiable que send_P)
    AsyncWebServerResponse* res =
      req->beginResponse_P(200,"text/html",(const uint8_t*)PAGE, strlen_P(PAGE));
    res->addHeader("Cache-Control","no-store");   // pas de mise en cache
    req->send(res);
  });

  // --- branchement du WebSocket ---
  ws.onEvent(onWsEvent);
  server.addHandler(&ws);
  server.begin();              // demarre le serveur
}

// ============================================================================
//  LOOP : execute en boucle indefiniment
// ============================================================================
uint32_t lastLcd=0;            // horodatage du dernier rafraichissement LCD
void loop(){
  ws.cleanupClients();         // nettoie les clients WebSocket deconnectes

  // Rafraichit le LCD au maximum toutes les 500ms, et seulement si necessaire.
  // On le fait ICI (dans loop) et pas dans le callback WebSocket, car ecrire
  // sur le LCD est lent : le faire pendant la reception couperait le dessin.
  if(lcdDirty && millis()-lastLcd>500){
    lcdDirty=false; lastLcd=millis();
    updateLCD();
  }
}
