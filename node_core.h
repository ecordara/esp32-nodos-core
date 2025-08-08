#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <EEPROM.h>
#include <PubSubClient.h>
#include <U8g2lib.h>
#include <ArduinoJson.h>

#ifndef OLED_SDA
#define OLED_SDA 21
#endif
#ifndef OLED_SCL
#define OLED_SCL 22
#endif

class OledUI {
public:
  U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2;
  bool ok{false};
  OledUI(): u8g2(U8G2_R0, /*reset=*/U8X8_PIN_NONE, /*scl=*/OLED_SCL, /*sda=*/OLED_SDA) {}
  void begin() {
    u8g2.begin();
    ok = true;
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x12_tr);
    u8g2.drawStr(0,12,"Iniciando...");
    u8g2.sendBuffer();
  }
  void drawMsg(const String &l1, const String &l2="", const String &l3="") {
    if(!ok) return;
    u8g2.clearBuffer();
    u8g2.setFont(u8g2_font_6x12_tr);
    u8g2.drawStr(0,12, l1.c_str());
    if(l2.length()) u8g2.drawStr(0,28, l2.c_str());
    if(l3.length()) u8g2.drawStr(0,44, l3.c_str());
    u8g2.sendBuffer();
  }
  template<typename Drawer>
  void drawCustom(Drawer d) { if(!ok) return; u8g2.clearBuffer(); d(u8g2); u8g2.sendBuffer(); }
};

struct WifiCred { uint32_t magic; char ssid[32]; char pass[64]; };

class NodeCore {
public:
  // Identidad / topics
  String nodeName{"Nodo"};
  String topicTelemetry, topicCmd, topicStatus;

  // Red y MQTT
  WebServer server{80};
  WiFiClient net;
  PubSubClient mqtt{net};

  // Pantalla
  OledUI ui;

  // Estado
  bool portalSaved{false};
  unsigned long lastScanTick{0};
  unsigned long lastDraw{0};
  uint32_t drawPeriodMs{500};

  // EEPROM WiFi
  static constexpr int EEPROM_SIZE = 512;
  static constexpr int WIFI_EE_ADDR = 128;
  static constexpr uint32_t WIFI_MAGIC = 0xA9A9A9A9;

  // Callbacks del nodo
  std::function<void(const JsonObject&)> onCmd = nullptr;  // comandos MQTT ya parseados
  std::function<void(U8G2&)> onDraw = nullptr;             // dibujar contenido específico

  // Broker
  String brokerHost{"192.168.100.38"};
  uint16_t brokerPort{1883};
  String brokerUser{""};
  String brokerPass{""};

  // -------- API --------
  void setNodeName(const String& name) {
    nodeName = name;
    topicTelemetry = "agua/" + nodeName + "/telemetry";
    topicCmd       = "agua/" + nodeName + "/cmd";
    topicStatus    = "agua/" + nodeName + "/status";
  }
  void setBroker(const String& host, uint16_t port, const String& user="", const String& pass="") {
    brokerHost=host; brokerPort=port; brokerUser=user; brokerPass=pass;
  }
  void begin() {
    EEPROM.begin(EEPROM_SIZE);
    ui.begin();
    ui.drawMsg("Nodo:", nodeName, "Iniciando...");
    wifiConnect();
    mqtt.setServer(brokerHost.c_str(), brokerPort);
    mqtt.setCallback([this](char* t, byte* p, unsigned int l){ this->handleCmd(t,p,l); });
    ensureMQTT();
  }
  void loop() {
    ensureMQTT();
    server.handleClient();
    mqtt.loop();
    if (millis()-lastDraw > drawPeriodMs) {
      lastDraw = millis();
      ui.drawCustom([&](U8G2& g){
        g.setFont(u8g2_font_6x12_tr);
        String head = "IP " + WiFi.localIP().toString() + (mqtt.connected() ? "  MQTT:OK" : "  MQTT:--");
        g.drawStr(0,12, head.c_str());
        if (onDraw) onDraw(g);
      });
    }
  }
  void publishTelemetry(const JsonDocument& d) {
    char buf[256]; size_t n = serializeJson(d, buf, sizeof(buf));
    mqtt.publish(topicTelemetry.c_str(), buf, true);
  }

private:
  // ---- WiFi helpers ----
  void saveWifi(const char* ssid, const char* pass) {
    WifiCred wc{WIFI_MAGIC,"",""};
    strncpy(wc.ssid, ssid, sizeof(wc.ssid)-1);
    strncpy(wc.pass, pass, sizeof(wc.pass)-1);
    EEPROM.put(WIFI_EE_ADDR, wc); EEPROM.commit();
  }
  bool loadWifi(String &s, String &p) {
    WifiCred wc; EEPROM.get(WIFI_EE_ADDR, wc);
    if (wc.magic != WIFI_MAGIC) return false;
    s=wc.ssid; p=wc.pass; return s.length()>0;
  }
  String scanOptionsHTML() {
    int n=WiFi.scanNetworks(); String o;
    for(int i=0;i<n;i++){
      String ss=WiFi.SSID(i); ss.replace("<","&lt;"); ss.replace(">","&gt;");
      o += "<option value=\\"" + ss + "\\">" + ss + " (" + String(WiFi.RSSI(i)) + " dBm)</option>";
    }
    if(o=="") o="<option>(sin redes)</option>";
    return o;
  }
  void startPortal() {
    String ap="SETUP-"+nodeName+"-"+String((uint32_t)ESP.getEfuseMac(),HEX).substring(4);
    WiFi.mode(WIFI_AP); WiFi.softAP(ap.c_str());
    ui.drawMsg("AP:", ap, "IP: 192.168.4.1");

    server.on("/", HTTP_GET, [this](){
      String h = String(F(
        "<!doctype html><meta charset='utf-8'><title>WiFi</title>"
        "<body style='font-family:sans-serif;background:#0f172a;color:#e5e7eb'>"
        "<h2>Configurar Wi-Fi</h2><form method='POST' action='/save'>"
        "<label>Red detectada <select name='ssid'>"
      ));
      h += scanOptionsHTML();
      h += F(
        "</select></label><br>"
        "<label>O SSID manual <input name='ssid_manual'></label><br>"
        "<label>Contraseña <input type='password' name='pass'></label><br>"
        "<button>Guardar</button></form></body>"
      );
      server.send(200,"text/html",h);
    });

    server.on("/save", HTTP_POST, [this](){
      String ssid = server.hasArg("ssid_manual") && server.arg("ssid_manual").length()
                    ? server.arg("ssid_manual") : server.arg("ssid");
      String pass = server.arg("pass");
      if(!ssid.length()){ server.send(400,"text/plain","SSID vacio"); return; }
      saveWifi(ssid.c_str(), pass.c_str());
      server.send(200,"text/html","Guardado. Reiniciando...");
      delay(500); ESP.restart();
    });

    server.begin();

    // Rotación de SSIDs en OLED
    unsigned long t0=millis(); int n=0, idx=0;
    while(millis()-t0 < 300000){ // 5 min
      server.handleClient();
      if(millis()-lastScanTick>5000){ n=WiFi.scanNetworks(); idx=0; lastScanTick=millis(); }
      if(ui.ok && n>0){
        ui.drawCustom([&](U8G2& g){
          g.setFont(u8g2_font_6x12_tr);
          g.drawStr(0,12,"Config WiFi");
          g.drawStr(0,28,"SSID:");
          g.setFont(u8g2_font_7x13_tr);
          String s = WiFi.SSID(idx % n);
          int w = g.getStrWidth(s.c_str()); int x=(128-w)/2; if(x<0)x=0;
          g.drawStr(x, 48, s.c_str());
        });
        idx++;
      }
      delay(250);
    }
    ESP.restart();
  }
  void wifiConnect() {
    String s,p;
    if(loadWifi(s,p)){
      WiFi.mode(WIFI_STA);
      WiFi.begin(s.c_str(), p.c_str());
      unsigned long t0=millis();
      while(WiFi.status()!=WL_CONNECTED && millis()-t0<15000) delay(200);
      if(WiFi.status()==WL_CONNECTED) return;
    }
    startPortal(); // no vuelve
  }

  // ---- MQTT ----
  void ensureMQTT() {
    if(mqtt.connected()) return;
    mqtt.setServer(brokerHost.c_str(), brokerPort);
    while(!mqtt.connected()){
      String cid = String("ESP32-")+nodeName+"-"+String((uint32_t)ESP.getEfuseMac(),HEX);
      if(mqtt.connect(cid.c_str(), brokerUser.c_str(), brokerPass.c_str(),
                      topicStatus.c_str(), 0, true, "offline")) {
        mqtt.publish(topicStatus.c_str(), "online", true);
        mqtt.subscribe(topicCmd.c_str());
      } else {
        ui.drawMsg("MQTT fallo", "reintentando...");
        delay(1500);
      }
    }
  }
  void handleCmd(char* topic, byte* payload, unsigned int len) {
    if(String(topic) != topicCmd) return;
    StaticJsonDocument<256> d;
    if(deserializeJson(d, payload, len)) return;
    if(onCmd) onCmd(d.as<JsonObject>());
  }
};