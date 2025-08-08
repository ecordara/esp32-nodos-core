#include <EEPROM.h>
void setup(){
  Serial.begin(115200);
  EEPROM.begin(512);
  for(int i=128;i<128+sizeof(uint32_t)+32+64;i++) EEPROM.write(i, 0x00);
  EEPROM.commit();
  Serial.println("WiFi creds borradas. Reiniciando...");
  delay(1000);
  ESP.restart();
}
void loop(){}