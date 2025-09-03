

#include <WiFi.h>
#include <WebServer.h> 
#include <WebSocketsServer.h>
#include <config.h>
#include <ArduinoJson.h>
#include <MQTTClient.h>

#define HSPIN 34 //HUMIDITY SENSOR PIN
#define RPIN 26 //RELAY PIN
#define LSPIN 33 //LIGHT SENSOR PIN

WebServer server(80);
WiFiClient network;
WebSocketsServer webSocket = WebSocketsServer(81);
MQTTClient mqtt = MQTTClient(256);

int interval=1000;
int relayInterval=500;
bool activateRelayInterval=false;
unsigned long previousTime=0;
unsigned long previousTime2=0;

void setup() {
  Serial.begin(115200);
  pinMode(HSPIN, INPUT);  
  pinMode(LSPIN, INPUT);  
  pinMode(RPIN,OUTPUT); 
  digitalWrite(RPIN,HIGH);  // when rpin is set to low the coil actuates

  delay(10);

  // We start by connecting to a WiFi network
  Serial.print("Connecting to ");
  Serial.println(ssid);
  delay(100);
 
  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  // When connected we print the local ip
  Serial.println("");
  Serial.println("WiFi connected.");
  Serial.println("IP address: ");
  Serial.println(WiFi.localIP());

  // We set the main navigation
  server.on("/",handleRoot); 
  server.onNotFound(handle404);

  // Starting the server
  server.begin();
  Serial.println("HTTP server started");
  webSocket.begin();                                  // start websocket
  webSocket.onEvent(webSocketEvent);
  Serial.println("WS started");
  connectToMQTT();

}

void loop() {
  //This handles the clients automatically
  server.handleClient();
  webSocket.loop();
  mqtt.loop();
  unsigned long currentTime = millis();
  if (activateRelayInterval) {
    previousTime2 = currentTime;
    digitalWrite(RPIN,LOW);
    activateRelayInterval = false;
  }
  if ((unsigned long)(currentTime - previousTime) >= interval) { //every second
    previousTime = currentTime;
    //Create the JSON to send it via http and mqtt
    String jsonString = "";                           
    StaticJsonDocument<200> doc;                      
    JsonObject object = doc.to<JsonObject>();
    int moisture = 100 - ((analogRead(HSPIN)*100)/4095);  //we get the moisture percentage  
    String light = (digitalRead(LSPIN)) ? "DARK":"CLEAR";     
    object["moisture"] = moisture;                   
    object["light"] = light;
    serializeJson(doc, jsonString);                   
    Serial.println(jsonString);
    //Sending string via both http & mqtt                       
    webSocket.broadcastTXT(jsonString);
    sendToMQTT(jsonString);
                                                  
  }
  if ((unsigned long)(currentTime - previousTime2) >= relayInterval) {
    previousTime2 = currentTime; //not really need to update this value but wanted to keep the interval standard
    digitalWrite(RPIN,HIGH);
  }
  
}

void handleRoot() {
  server.send(200, "text/html", Htmlcode());
 }

void handle404 () {
  server.send(404, "text/plain", "Not found");
}

String Htmlcode () {
  String html;
  html = "<!DOCTYPE html><html><head>  <style>    .button {      border: none;      color: white;      padding: 16px 32px;      text-align: center;      text-decoration: none;      display: inline-block;      font-size: 16px;      margin: 4px 2px;      transition-duration: 0.4s;      cursor: pointer;      align: center;    }    .button1 {      background-color: white;      color: black;      border: 2px solid #04AA6D;    }    .button1:hover {      background-color: #04AA6D;      color: white;  </style></head><body>  <h1>ESP32 Strawberry Watering</h1>  <p><b>Moisture(%): </b> <span id='moisture'>N/A</span></p>  <p><b>Luminousity: </b> <span id='light'>N/A</span></p> <button id=\"boobaloo\" class=\"button button1\">Water Now</button></body><script>  var Socket;  document.getElementById('boobaloo').addEventListener('click', button_send_back);  function init() {    Socket = new WebSocket('ws://' + window.location.hostname + ':81/');    Socket.onmessage = function(event) {      processCommand(event);    };  }  function button_send_back() {    var msg = {      command: 'activate_relay'   };    Socket.send(JSON.stringify(msg));  }  function processCommand(event) {    var obj = JSON.parse(event.data);    document.getElementById('moisture').innerHTML = obj.moisture;    document.getElementById('light').innerHTML = obj.light;    console.log(obj.moisture);    console.log(obj.light);  }  window.onload = function(event) {    init();  }</script></html>";
  return html;
}

void webSocketEvent(byte num, WStype_t type, uint8_t * payload, size_t length) {     
  switch (type) {                                    
    case WStype_DISCONNECTED:                         
      Serial.println("Client disconnected");
      break;
    case WStype_CONNECTED:                           
      Serial.println("Client connected");
      break;
    case WStype_TEXT:                                 // if a client has sent data, then type == WStype_TEXT, in this example any type of text would suffice as there is only 1 action to take activate the relay, but wanted to practice the json comms
      StaticJsonDocument<200> doc;                    
      DeserializationError error = deserializeJson(doc, payload);
      if (error) {
        Serial.print(F("deserializeJson() failed: "));
        Serial.println(error.f_str());
        return;
      }
      else {
        JsonObject object = doc.as<JsonObject>();
        String command = object["command"];
        Serial.print(command);
        if (command == "activate_relay") { //could map the different options to integers to use a switch statement
            /*digitalWrite(RPIN,LOW); //also could use a timer and interruption, but unsure on how it would interact with comms, for the scope of this project dosen't seem necessary
            delay(500);
            digitalWrite(RPIN,HIGH);*/
            activateRelayInterval=true;
        }
      }
      Serial.println("");
      break;
  }
}

void connectToMQTT() {
  // Connect to the MQTT broker
  mqtt.begin(MQTT_BROKER_ADRRESS, MQTT_PORT, network);

  // Create a handler for incoming messages
  mqtt.onMessage(messageHandler);

  Serial.print("ESP32 - Connecting to MQTT broker");

  while (!mqtt.connect(MQTT_CLIENT_ID, MQTT_USERNAME, MQTT_PASSWORD)) {
    Serial.print(".");
    delay(100);
  }
  Serial.println();

  if (!mqtt.connected()) {
    Serial.println("ESP32 - MQTT broker Timeout!");
    return;
  }

  // Subscribe to a topic, the incoming messages are processed by messageHandler() function
  if (mqtt.subscribe(SUBSCRIBE_TOPIC))
    Serial.print("ESP32 - Subscribed to the topic: ");
  else
    Serial.print("ESP32 - Failed to subscribe to the topic: ");

  Serial.println(SUBSCRIBE_TOPIC);
  Serial.println("ESP32 - MQTT broker Connected!");
}

void sendToMQTT(String jsonmsg) {

  mqtt.publish(PUBLISH_TOPIC, jsonmsg);

  Serial.println("ESP32 - sent to MQTT:");
  Serial.print("- topic: ");
  Serial.println(PUBLISH_TOPIC);
  Serial.print("- payload:");
  Serial.println(jsonmsg);
}

void messageHandler(String &topic, String &payload) { // In this case since I am just receiving what I send (sending same topic to which the esp is subscribed) so I it is only printing for test purposes
  Serial.println("ESP32 - received from MQTT:");
  Serial.println("- topic: " + topic);
  Serial.println("- payload:");
  Serial.println(payload);
}
