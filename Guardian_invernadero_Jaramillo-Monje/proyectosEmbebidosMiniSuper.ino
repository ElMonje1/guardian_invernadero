#include <esp_now.h>
#include <WiFi.h>

// Dirección MAC del carro o broadcast general
uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

const int pin = 4; // GPIO 4 (A4 en ESP32-C3 SuperMini)

// Cambia a 1 para la Planta 1 y a 2 para la Planta 2
const int ID_PLANTA = 2; 

typedef struct struct_message {
    int idPlanta;
    int humedad;
} struct_message;

struct_message datosMyPlant;

// Callback actualizado para la nueva versión de la librería ESP32
void OnDataSent(const wifi_tx_info_t *info, esp_now_send_status_t status) {
  // Puedes dejarlo vacío o usarlo para depurar el estado del envío
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  WiFi.mode(WIFI_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("Error al inicializar ESP-NOW");
    return;
  }

  esp_now_register_send_cb(OnDataSent);

  // Registrar peer (emparejamiento)
  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.channel = 0;  
  peerInfo.encrypt = false;
  
  if (esp_now_add_peer(&peerInfo) != ESP_OK){
    Serial.println("Falló al agregar el peer");
    return;
  }
}

void loop() {
  int valorCrudo = analogRead(pin); 
  
  // Convertir lectura analógica a porcentaje (0 a 100)
  int porcentaje = map(valorCrudo, 4095, 1500, 0, 100);
  porcentaje = constrain(porcentaje, 0, 100);

  datosMyPlant.idPlanta = ID_PLANTA;
  datosMyPlant.humedad = porcentaje;

  // Enviar mensaje por ESP-NOW
  esp_now_send(broadcastAddress, (uint8_t *) &datosMyPlant, sizeof(datosMyPlant));

  Serial.print("Planta ");
  Serial.print(ID_PLANTA);
  Serial.print(" - Humedad: ");
  Serial.print(porcentaje);
  Serial.println("%");

  delay(5000); // Envía cada 5 segundos
}