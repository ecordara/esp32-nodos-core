#include "node_core.h"

// Pines (ACTIVE-LOW)
#define R1 23   // Llenado
#define R2 5    // Presurizadora (libre de I2C)

// Sensor
#define PIN_SENSOR_ADC 34
#define PIN_SENSOR_EN  13

// Config del nodo
struct CfgAgua {
  uint8_t umbralAlto = 80;
  uint8_t umbralBajo = 45;
  uint8_t protPres   = 25;
  uint8_t reactPres  = 28;
  float   H          = 3.0;
  uint8_t modoLlenado = 0; // 0=AUTO,1=MANUAL_ON,2=MANUAL_OFF
  uint8_t modoPres    = 0; // 0=AUTO,1=MANUAL_ON,2=MANUAL_OFF
} cfg;

const int ADC_MIN = 800, ADC_MAX = 3200;
float ema=-1; int medBuf[7]; int mbIdx=0;

inline void setR(int pin, bool on){ digitalWrite(pin, on?LOW:HIGH); }
float clampf(float v, float lo, float hi){ return v<lo?lo:(v>hi?hi:v); }

uint16_t leerADC(){
  digitalWrite(PIN_SENSOR_EN, HIGH); delay(15);
  int v = analogRead(PIN_SENSOR_ADC);
  digitalWrite(PIN_SENSOR_EN, LOW);
  return v;
}
uint8_t nivelPct(){
  int adc = leerADC();
  medBuf[mbIdx++ % 7] = adc;
  int t[7]; memcpy(t, medBuf, sizeof(t));
  for(int i=0;i<7;i++) for(int j=i+1;j<7;j++) if(t[j]<t[i]){int k=t[i]; t[i]=t[j]; t[j]=k;}
  int med = t[3];
  if(ema<0) ema = med;
  ema = 0.4f*med + 0.6f*ema;
  float pct = 100.f * ((ema - ADC_MIN) / float(ADC_MAX - ADC_MIN));
  return (uint8_t)clampf(pct+0.5f, 0, 100);
}

void control(uint8_t nivel){
  static bool lastR1=false, onR1=false;
  if (cfg.modoLlenado==1) onR1=true;
  else if (cfg.modoLlenado==2) onR1=false;
  else {
    if(!lastR1 && nivel <= (cfg.umbralBajo>cfg.H ? cfg.umbralBajo-cfg.H : cfg.umbralBajo)) onR1=true;
    else if(lastR1 && nivel >= (cfg.umbralAlto+cfg.H)) onR1=false;
    else onR1=lastR1;
  }
  setR(R1, onR1); lastR1=onR1;

  static bool lastR2=false, onR2=false;
  if (cfg.modoPres==1) onR2=true;
  else if (cfg.modoPres==2) onR2=false;
  else {
    if (nivel <= cfg.protPres) onR2=false;
    else if (nivel >= cfg.reactPres) onR2=true;
    else onR2=lastR2;
  }
  setR(R2, onR2); lastR2=onR2;
}

NodeCore core;
unsigned long lastSense=0, lastTele=0;
uint8_t currentNivel=0;
int currentR1=0, currentR2=0;

void setup() {
  Serial.begin(115200);
  pinMode(PIN_SENSOR_EN, OUTPUT); digitalWrite(PIN_SENSOR_EN, LOW);
  pinMode(PIN_SENSOR_ADC, INPUT);
  pinMode(R1, OUTPUT); pinMode(R2, OUTPUT);
  setR(R1,false); setR(R2,false);

  core.setNodeName("Agua_Sanitaria");
  core.setBroker("192.168.100.38", 1883, "", "");

  core.onCmd = [](const JsonObject& d){
    if (d.containsKey("rele")) {
      const char* r = d["rele"]; int st = d["state"] | 0;
      if(!strcmp(r,"R1")){ setR(R1, st==1); cfg.modoLlenado = st?1:2; }
      if(!strcmp(r,"R2")){ setR(R2, st==1); cfg.modoPres    = st?1:2; }
    }
    if (d.containsKey("set_mode")) {
      auto m = d["set_mode"].as<JsonObject>();
      auto norm=[](const char* s){ if(!s)return 0; if(!strcmp(s,"MANUAL_ON"))return 1; if(!strcmp(s,"MANUAL_OFF"))return 2; return 0; };
      if(m.containsKey("llenado")) cfg.modoLlenado = norm(m["llenado"]);
      if(m.containsKey("presion")) cfg.modoPres    = norm(m["presion"]);
    }
    if (d.containsKey("set_cfg")) {
      auto c = d["set_cfg"].as<JsonObject>();
      if(c.containsKey("low"))   cfg.umbralBajo  = (uint8_t)c["low"];
      if(c.containsKey("high"))  cfg.umbralAlto  = (uint8_t)c["high"];
      if(c.containsKey("prot"))  cfg.protPres    = (uint8_t)c["prot"];
      if(c.containsKey("react")) cfg.reactPres   = (uint8_t)c["react"];
      if(c.containsKey("h"))     cfg.H           = (float)c["h"];
    }
  };

  core.onDraw = [] (U8G2& g){
    extern uint8_t currentNivel; extern int currentR1, currentR2;
    char pct[16]; snprintf(pct,sizeof(pct),"%3d%%",(int)currentNivel);
    g.setFont(u8g2_font_logisoso20_tr);
    int w=g.getStrWidth(pct); int x=(128-w)/2;
    g.drawStr(x, 38, pct);

    int bx=12, by=44, bw=104, bh=12;
    g.drawFrame(bx,by,bw,bh);
    int fill = (int)((bw-2)*currentNivel/100.0f);
    if(fill<0) fill=0; if(fill>bw-2) fill=bw-2;
    g.drawBox(bx+1,by+1,fill,bh-2);

    g.setFont(u8g2_font_6x12_tr);
    char foot[24]; snprintf(foot,sizeof(foot),"R1:%d  R2:%d", currentR1, currentR2);
    g.drawStr(0, 62, foot);
  };

  core.begin();
}

void loop() {
  core.loop();
  unsigned long now = millis();
  if (now - lastSense >= 1000) {
    lastSense = now;
    currentNivel = nivelPct();
    control(currentNivel);
    currentR1 = (digitalRead(R1)==LOW)?1:0;
    currentR2 = (digitalRead(R2)==LOW)?1:0;

    if (now - lastTele >= 5000) {
      lastTele = now;
      StaticJsonDocument<192> d;
      d["nodo"]   = "Agua_Sanitaria";
      d["nivel"]  = currentNivel;
      d["r1"]     = currentR1;
      d["r2"]     = currentR2;
      d["fw"]     = "AS-1.0.0";
      d["uptime"] = (uint32_t)(millis()/1000);
      core.publishTelemetry(d);
    }
  }
}