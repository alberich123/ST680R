/*
Werte über DAC auf analogem Multimeter ausgeben.

Ausgabe funktioniert, inkl. Beschleunigen / Abbremsen bei Werteänderun.
Mangels WLAN dann auf ESP32 C6 umgezogen

*/

#define DAC_PIN A0 // Make code a bit more legible




float x = 0; // Value to take the sin of
float increment = 0.0005;  // Value to increment x by each time
//int frequency = 440; // Frequency of sine wave

unsigned long last_millis;
const unsigned long step_millis = 100; // one step every xxx ms

int status = 0; // 0=idle;1=rampup; 2=rampdown
int statusStep = 0;
int statusStepMax = 0; // (ssmax * step_millis = Zeit für den move)
float rampFactor = 0;
float delta = 0; // von src nach dst...
float src=0;
float dst=0;
float dst_percent = 0;

int dbgStep = 0;
int dbgArr[] = {10,90,10,90,80,90,80,90,10,20,10,20};
const unsigned long dbg_hold_value_ms = 5000; // So lange halten wir den Wert

#if defined(LED_BUILTIN)
  const int led =  LED_BUILTIN;
#else
  #if (ESP32)
    // Using pin 13 will crash ESP32_C3
    const int led =  2;
  #else
    const int led =  13;
  #endif
#endif

void setup() 
{
  analogWriteResolution(10); // Set analog out resolution to max, 10-bits
  analogReadResolution(12); // Set analog input resolution to max, 12-bits

  pinMode(led, OUTPUT);
  digitalWrite(led, 0);

  Serial.begin(9600);

   while (!Serial && millis() < 5000);

  Serial.print(F("\nStarting application."));

  last_millis = millis();
}

void loop() 
{
  /*
  // Generate a voltage value between 0 and 1023. 
  // Let's scale a sin wave between those values:
  // Offset by 511.5, then multiply sin by 511.5.
  float factor = 247; //247*2=2V  511.5;

  int dacVoltage = (int)(factor + factor * cos(x) * -1);
  x += increment; // Increase value of x

  // Generate a voltage between 0 and 3.3V.
  // 0= 0V, 1023=3.3V, 512=1.65V, etc.
  analogWrite(DAC_PIN, dacVoltage);

  // Now read A1 (connected to A0), and convert that
  // 12-bit ADC value to a voltage between 0 and 3.3.
  //float voltage = analogRead(A1) * 3.3 / 4096.0;
  //Serial.println(voltage); // Print the voltage.
  delay(1); // Delay 1ms
  */


if ((status==0) && (millis()>last_millis+dbg_hold_value_ms)) {
  if (dbgStep<(sizeof(dbgArr)/sizeof(int))) {
    setTarget(dbgArr[dbgStep]);
    delay(50);
    dbgStep++;
  } else {
    dbgStep = 0;
  }
}



//-- Fazit: hoch muss die Zeit relaiv zu Delta sein, feste Zeit bringts nicht. Runter muss anders gedämpft werden als hoch.


  if (status!=0) {
    unsigned long akt_millis = millis();
    unsigned long delta_millis;
    if (akt_millis < last_millis) {
      // Überlauf millis
      delta_millis = 0xffff - last_millis;
      delta_millis += akt_millis;
    } else {
      delta_millis = akt_millis - last_millis;
    }
    if (delta_millis>=step_millis) {
      Serial.print(akt_millis);
      Serial.print("(");
      Serial.print(delta_millis);
      Serial.print(")");
      // step
      last_millis += step_millis;
      if (status==1) {
        // Rampup
        dst = src + (pow(statusStep, 2) / rampFactor) * delta / 2;
      } else {
        // Rampdown
        dst = src + delta - (pow((statusStepMax/2) - statusStep, 2) / rampFactor) * delta / 2;
      }
      analogWrite(DAC_PIN, dst);
      
      Serial.print(" - Target ");
      Serial.print(dst_percent);
      Serial.print("%");

      Serial.print(" - Status ");
      Serial.print(status);
      Serial.print(".");
      Serial.print(statusStep);
      Serial.print(": ");
      Serial.println(dst);


      statusStep++;
      if (statusStep>(statusStepMax/2)) {
        statusStep = 0;
        if (status<2) {
          status++;
        } else {
          status = 0;
        }
      }      
    }
  }
  

}

void setTarget(float percent) {
  if (status==0) {
    dst_percent = percent;
    src = dst; // letzten Wert als Ausgansbasis
    float max = 494; // Vollausschlag
    dst = max * (percent / 100);
    delta = dst - src;
    int timeFactor = (delta>=0) ? 30 : 40;
    statusStepMax = abs(delta) / max * timeFactor + 20; // dynamische Zeit für Move
    rampFactor = pow((statusStepMax / 2), 2);
    statusStep = 0;

    Serial.print("Val changed from ");
    Serial.print(src);
    Serial.print(" to ");
    Serial.print(dst);
    Serial.print(" using ");
    Serial.print(statusStepMax);
    Serial.println(" steps ");

    last_millis = millis();
    status = 1; // Rampup

  } else {
    Serial.println("Failed to set target");
  }
}

