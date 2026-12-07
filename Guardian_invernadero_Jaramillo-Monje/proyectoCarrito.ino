#include <WiFi.h>
#include <WebServer.h>
#include <esp_now.h>




const char* ssid = "carrito";
const char* password = "12345678";

WebServer server(80);

const int SENSOR=4;

//variable boleana para el estado de automatico a manual 
bool modoAutomatico = false;

// Variables globales para la humedad de las plantas
int humedadPlanta1 = 0;
int humedadPlanta2 = 0;

// Estructura para recibir los datos por ESP-NOW (debe ser idéntica en los sensores)
typedef struct struct_message {
    int idPlanta; // 1 para Planta 1, 2 para Planta 2
    int humedad;
} struct_message;

struct_message datosRecibidos;

//Pines para motores
//Motor A
const int IN1 = 23;//naranja
const int IN2 = 18;//rojo
//Motor B
const int IN3 = 17;//azul 
const int IN4 = 16;//negro

const int PWM_FREQ = 5000;  //Frecuencia del PWM, com 5 kHz el motor no "siente" los pulsos individuales es lo más común
const int PWM_RES  = 8;     //Resolución de 8 bits, se puede regular la velocidad en 256 pasos discretos rango de 0 a 255 (2^8). No es necesaria mayor precisión.
//Velocidades para Manual
const int velMedia = 180;
const int velMediaB = 190;   //Se crea otra velocidad media para el motorB (llanta derecha) para equilibrar el avance
const int velCompleta = 255;
//Velocidad para Automático
const int velModAutomatico = 80;
bool buscarDerecha = true;        //Para la búsqueda oscilante (en zigzag) 
unsigned long tiempoBusqueda = 0; //Tiempo que va a ir aumentando el giro para encontrar el camino.




const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1, user-scalable=no">
<title>Carrito ESP32</title>

<style>
*{
  margin:0;
  padding:0;
  box-sizing:border-box;
}

body{
  background:#111;
  color:#fff;
  font-family:Arial,sans-serif;
  display:flex;
  flex-direction:column;
  align-items:center;
  justify-content:center;
  min-height:100vh;
  user-select:none;
}

h1{
  color:#00e5ff;
  font-size:24px;
  margin-bottom:10px;
}

#status{
  font-size:24px;
  font-weight:bold;
  margin-bottom:20px;
  min-height:35px;
  color:#ffffff;
}

#modo{
  margin-bottom:20px;
  font-size:18px;
  color:#00e5ff;
}

/* Estilos para los indicadores de sensores */
.sensors-container {
  display: flex;
  gap: 15px;
  margin-bottom: 20px;
  width: 220px;
  justify-content: space-between;
}

.sensor-card {
  background: #1a1a2e;
  border: 1px solid #00e5ff;
  border-radius: 10px;
  padding: 8px 12px;
  text-align: center;
  flex: 1;
}

.sensor-card h3 {
  font-size: 12px;
  color: #00e5ff;
  margin-bottom: 4px;
}

.sensor-card span {
  font-size: 18px;
  font-weight: bold;
  color: #fff;
}

#zone{
  width:220px;
  height:220px;
  border-radius:50%;
  background:#1a1a2e;
  border:2px solid #00e5ff;
  position:relative;
  touch-action:none;
}

#stick{
  width:66px;
  height:66px;
  border-radius:50%;
  background:#00e5ff;
  position:absolute;
  top:77px;
  left:77px;
  pointer-events:none;
}

.arr{
  position:absolute;
  color:#00e5ff;
  font-size:20px;
}

.up{
  top:6px;
  left:50%;
  transform:translateX(-50%);
}

.dn{
  bottom:6px;
  left:50%;
  transform:translateX(-50%);
}

.lt{
  left:6px;
  top:50%;
  transform:translateY(-50%);
}

.rt{
  right:6px;
  top:50%;
  transform:translateY(-50%);
}

.botones{
  margin-top:25px;
  display:flex;
  gap:10px;
}

button{
  padding:12px 20px;
  border:none;
  border-radius:10px;
  background:#00e5ff;
  color:black;
  font-weight:bold;
  cursor:pointer;
}

button:hover{
  background:#00bcd4;
}
</style>
</head>

<body>

<h1>CARRO ESP32</h1>

<div id="modo">
MODO MANUAL
</div>

<div id="status">
DETENIDO
</div>

<!-- Indicadores de humedad arriba de la palanca -->
<div class="sensors-container">
  <div class="sensor-card">
    <h3>PLANTA 1</h3>
    <span id="hum1">0%</span>
  </div>
  <div class="sensor-card">
    <h3>PLANTA 2</h3>
    <span id="hum2">0%</span>
  </div>
</div>

<div id="zone">
  <div id="stick"></div>

  <span class="arr up">A</span>
  <span class="arr dn">R</span>
  <span class="arr lt">I</span>
  <span class="arr rt">D</span>
</div>

<div class="botones">
  <button onclick="activarManual()">
    Manual
  </button>

  <button onclick="activarAutomatico()">
    Automático
  </button>
</div>

<script>

const zone = document.getElementById('zone');
const stick = document.getElementById('stick');
const statusEl = document.getElementById('status');
const modoEl = document.getElementById('modo');
const hum1El = document.getElementById('hum1');
const hum2El = document.getElementById('hum2');

const R = 110;
const SR = 33;

let lastCmd = '';
let dragging = false;

function getCmd(x,y){

  const d = Math.sqrt(x*x+y*y);

  if(d < 28)
      return 'freno';

  if(Math.abs(x) > Math.abs(y))
      return x > 0 ? 'derecha' : 'izquierda';

  return y > 0 ? 'reversa' : 'avanzar';
}

const labels = {
  avanzar:'AVANZANDO',
  reversa:'REVERSA',
  izquierda:'IZQUIERDA',
  derecha:'DERECHA',
  freno:'DETENIDO'
};

function applyPos(cx,cy){

  const rect = zone.getBoundingClientRect();

  let x = cx - rect.left - R;
  let y = cy - rect.top - R;

  const dist = Math.sqrt(x*x+y*y);

  if(dist > R-SR){
    x = x/dist*(R-SR);
    y = y/dist*(R-SR);
  }

  stick.style.left = (R+x-SR)+'px';
  stick.style.top = (R+y-SR)+'px';

  const cmd = getCmd(x,y);

  statusEl.innerText = labels[cmd];

  if(cmd !== lastCmd){
      lastCmd = cmd;
      fetch('/'+cmd);
  }
}

function resetStick(){

  stick.style.left = (R-SR)+'px';
  stick.style.top = (R-SR)+'px';

  statusEl.innerText = "DETENIDO";

  if(lastCmd !== 'freno'){
      lastCmd = 'freno';
      fetch('/freno');
  }
}

function activarManual(){
  fetch('/manual');
  modoEl.innerText = "MODO MANUAL";
}

function activarAutomatico(){
  fetch('/automatico');
  modoEl.innerText = "MODO AUTOMATICO";
}

// Consultar valores de humedad al ESP32 cada segundo
setInterval(() => {
  fetch('/datos')
    .then(response => response.json())
    .then(data => {
      hum1El.innerText = data.hum1 + "%";
      hum2El.innerText = data.hum2 + "%";
    })
    .catch(err => console.error("Error al obtener sensores", err));
}, 1000);

zone.addEventListener('touchstart', e=>{
  e.preventDefault();
  dragging=true;
  applyPos(e.touches[0].clientX,e.touches[0].clientY);
},{passive:false});

window.addEventListener('touchmove', e=>{
  if(dragging)
    applyPos(e.touches[0].clientX,e.touches[0].clientY);
});

window.addEventListener('touchend', ()=>{
  if(dragging){
    dragging=false;
    resetStick();
  }
});

zone.addEventListener('mousedown', e=>{
  dragging=true;
  applyPos(e.clientX,e.clientY);
});

window.addEventListener('mousemove', e=>{
  if(dragging)
    applyPos(e.clientX,e.clientY);
});

window.addEventListener('mouseup', ()=>{
  if(dragging){
    dragging=false;
    resetStick();
  }
});

</script>
</body>
</html>
)rawliteral";

// Función de retrollamada cuando se reciben datos por ESP-NOW
void OnDataRecv(const uint8_t *mac, const uint8_t *incomingData, int len) {
  memcpy(&datosRecibidos, incomingData, sizeof(datosRecibidos));
  
  if (datosRecibidos.idPlanta == 1) {
    humedadPlanta1 = datosRecibidos.humedad;
  } else if (datosRecibidos.idPlanta == 2) {
    humedadPlanta2 = datosRecibidos.humedad;
  }
}

void setup(){
  /* se modifican los pinMode por ledcAttach() que funciona para comfigurar como salida pwm en el esp32
  Nota: De los 256 valores, los primeros 100 (1 a 100) no realizan movimiento suficiente por lo que se descartan (zona muerta)
  los que realmente importan son los ultimos 155 por lo que la mitad de velocidad de los motores es de 155/2=77.5 
  77 o 78 + 100 es un aproximado de 180 para el 50% de velocidad (el 100% es 255 o HIGH en el caso anterior de pinMode) 
  y 0 es detenido o LOW */
  ledcAttach(IN1, PWM_FREQ, PWM_RES);
  ledcAttach(IN2, PWM_FREQ, PWM_RES);
  ledcAttach(IN3, PWM_FREQ, PWM_RES);
  ledcAttach(IN4, PWM_FREQ, PWM_RES);
  
  /*
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  */
  
  pinMode(SENSOR, INPUT);

  Serial.begin(115200);

  WiFi.softAP(ssid, password);

  IPAddress IP = WiFi.softAPIP();

  Serial.println("Punto de acceso creado");
  Serial.print("IP: ");
  Serial.println(IP);

  // Inicializar ESP-NOW
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error al inicializar ESP-NOW");
    return;
  }

   // Registrar la función de recepción
  esp_now_register_recv_cb(esp_now_recv_cb_t(OnDataRecv));

  server.on("/", []() {
    Serial.println("Inicio");
    server.send_P(200, "text/html; charset=utf-8", index_html);
  });

  // Ruta independiente para entregar los datos a la interfaz web
  server.on("/datos", []() {
    String json = "{";
    json += "\"hum1\":" + String(humedadPlanta1) + ",";
    json += "\"hum2\":" + String(humedadPlanta2);
    json += "}";
    server.send(200, "application/json", json);
  });

  server.on("/manual", []() {
    Serial.println("Manual");
    modoAutomatico = false;
    frenoActivoTotal();
    server.send(200, "text/plain", "Modo Manual");
  });

  server.on("/automatico", []() {
    Serial.println("Automatico");
    modoAutomatico = true;
    server.send(200, "text/plain", "Modo Automatico");
  });

  server.on("/freno", [](){
    Serial.println("Freno");
    frenoActivoTotal();
    server.send(200, "text/plain", "OK");
  });

  server.on("/avanzar", [](){
    Serial.println("Avanzar");
    if (!modoAutomatico) {
      avanzar(velMedia,velMediaB);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/reversa", [](){
    Serial.println("Reversa");
    if (!modoAutomatico) {
      retroceder(velMediaB, velMedia);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/izquierda", [](){
    Serial.println("izquierda");
    if (!modoAutomatico) {
      girarIzquierda(velMediaB);
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/derecha", [](){
    Serial.println("derecha");
    if (!modoAutomatico) {
      girarDerecha(velMedia);
    }
    server.send(200, "text/plain", "OK");
  });

  server.begin();
}

void seguirLinea() {
  int lectura = digitalRead(SENSOR);

  if (lectura == HIGH){  //si detecta negro
      avanzar(velModAutomatico, velModAutomatico);
  }else{                //si no, entonces detecta blanco hay que buscar el camino
    if (buscarDerecha){ //primero buscamos a la derecha
      girarDerecha(velModAutomatico);
    }else{              //si no, a la izquierda
      girarIzquierda(velModAutomatico+15);
    }
    if (millis() - tiempoBusqueda > 150){
      buscarDerecha = !buscarDerecha;
      tiempoBusqueda = millis();
    }
  }


  /*valorLuz = analogRead(sensorPin);  // Lee el valor analógico de 0 a 4095

  Serial.print("Valor crudo (ESP32 - GPIO 4): ");
  Serial.print(valorLuz);
  Serial.print(" -> Estado: ");

  // --- RANGOS PARA 0 - 4095 ---
  if (valorLuz > 2000) {
    Serial.println("Rango 3: Superficie OSCURA (Negro)");
    avanzar(velModAutomatico, velModAutomatico);
    
  } 
  else if (valorLuz >= 200 && valorLuz <= 2000) {
    Serial.println("Rango 2: Superficie INTERMEDIA (Azul)");
    girarDerecha(velModAutomatico);
  } 
  else {
    Serial.println("Rango 1: Superficie MUY CLARA (Amarillo)");
    girarIzquierda(velModAutomatico);
  }*/

}

/*
Los digitalWrite(pin, HIG o LOW) se cambiarán por ledcWrite(pin, (0-255))
*/
void avanzar(int velMedA,int velMedB){
  //Giran hacia delante
  //Motor A
  ledcWrite(IN1, velMedA);
  ledcWrite(IN2, 0);
  //Motor B
  ledcWrite(IN3, 0);
  ledcWrite(IN4, velMedB);
}

void retroceder(int velMedA,int velMedB){
  //Giran hacia atrás
  //Motor A
  ledcWrite(IN1, 0);
  ledcWrite(IN2, velMedA);
  //Motor B
  ledcWrite(IN3, velMedB);
  ledcWrite(IN4, 0);
}

void girarDerecha(int velMed){
  //Rota el motor A (llanta izquierda) en el sentido contrario de las manecillas del reloj para avanzar
  ledcWrite(IN1, velMed);     //Pin 23 enciende velMedia
  ledcWrite(IN2, 0);            //Pin 18 apaga
  //Detenemos el motor B (llanta derecha)
  ledcWrite(IN3, velCompleta);  //Pin 17 enciende
  ledcWrite(IN4, velCompleta);  //Pin 16 enciende
}

void girarIzquierda(int velMed){
  //Detenemos el motor A (llanta izquierda)
  ledcWrite(IN1, velCompleta);  //Pin 23 enciende
  ledcWrite(IN2, velCompleta);  //Pin 18 enciende
  //Rota el motor B (llanta derecha) en el sentido de las manecillas del reloj para avanzar
  ledcWrite(IN3, 0);            //Pin 17 apaga
  ledcWrite(IN4, velMed);     //Pin 16 enciende
}

void frenoActivoA(){
  //Motor A Se frena con freno activo (ambos en high)
  ledcWrite(IN1, velCompleta);  //Pin 23 enciende
  ledcWrite(IN2, velCompleta);  //Pin 18 enciende
}

void frenoActivoB(){
  //Motor B, utilizamos freno activo en el motor B, se puede utilizar freno libre o suave con low low o 0 y 0
  ledcWrite(IN3, velCompleta);
  ledcWrite(IN4, velCompleta);
}

void frenoActivoTotal(){
  //Detenemos amos motores: Motor A
  ledcWrite(IN1, velCompleta);
  ledcWrite(IN2, velCompleta);
  //Motor B
  ledcWrite(IN3, velCompleta);
  ledcWrite(IN4, velCompleta);
}

void loop(){
  server.handleClient();  //Iniciamos el servidor

  if (modoAutomatico) {   //Para el cambio de manual a automático
    seguirLinea();        //El carro se mueve con el seguidor de linea
  }
}