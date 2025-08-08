#include <Wire.h>
void setup(){
  Serial.begin(115200);
  Wire.begin(21,22);
  Serial.println("Escaneando I2C...");
  for(byte addr=1; addr<127; addr++){
    Wire.beginTransmission(addr);
    if(Wire.endTransmission()==0){
      Serial.print("Encontrado: 0x"); Serial.println(addr, HEX);
    }
  }
  Serial.println("Fin.");
}
void loop(){}