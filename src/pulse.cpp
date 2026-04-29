#include "Particle.h"
SYSTEM_MODE(AUTOMATIC);
SYSTEM_THREAD(ENABLED);
SerialLogHandler logHandler(LOG_LEVEL_WARN);

#define ARDUINOJSON_ENABLE_ARDUINO_STRING 1
#include <ArduinoJson.h>
#include <PulseSensorAmped.h>
#include "SparkFunMicroOLED.h"

#define BLYNK_TEMPLATE_ID "TMPL2TpXzrWQb"
#define BLYNK_TEMPLATE_NAME "BPM"
#define BLYNK_AUTH_TOKEN "<YOUR_TOKEN>"
#include <blynk.h>

const int PIN_RED = A5;
const int PIN_GREEN = MOSI;
const int PIN_BLUE = MISO;

const int PIN_BUTTON = D3;
int prevButtonVal = HIGH;

const int PIN_PULSE = A1;
PulseSensor PulseSensorAmped;
int beatAvg = 0;
int heartRate = 0;

const int BUFFER_SIZE = 5;
int hrBuffer[BUFFER_SIZE] = {0};
int bufIndex = 0;
int count = 0;

const int PIN_SERVO = A2;
Servo servo;
int servoAngle = 90; //15-165

MicroOLED oled(MODE_I2C, 9, 1);
int songBpm = 0;

unsigned long prevMillisPublish = 0;
const unsigned long INTERVAL_PUBLISH = 5000; //5 sec

enum Mode { Calm, Sync, Energy };
Mode currentMode = Sync;

enum Playback { Play, Stop, Prev, Next };
Playback currentPlay = Play;

void changeRGBColor(int r, int g, int b){
  analogWrite(PIN_RED, r);
  analogWrite(PIN_GREEN, g);
  analogWrite(PIN_BLUE, b);
}

void updateMode() {
  switch (currentMode) {
    case Calm:
      Blynk.virtualWrite(V0, 0);
      Blynk.virtualWrite(V1, "Calm");
      changeRGBColor(0, 0, 255); //blue
      break;
    case Sync:
      Blynk.virtualWrite(V0, 1);
      Blynk.virtualWrite(V1, "Sync");
      changeRGBColor(0, 255, 0); //green
      break;
    case Energy:
      Blynk.virtualWrite(V0, 2);
      Blynk.virtualWrite(V1, "Energy");
      changeRGBColor(255, 0, 0); //red
      break;
  }
  Particle.publish("mode", (int)currentMode);
}

void getNextMode() {
  currentMode = (Mode)((currentMode + 1) % 3);
  updateMode();
}

void updateOLED() {
  oled.clear(PAGE); 
  oled.setFontType(1);
  oled.setCursor(0,0);
  oled.print("SHR:");
  if (heartRate < 50 || heartRate > 200) 
      oled.print("---");
  else
      oled.print(String(heartRate));
  oled.setCursor(0,20);
  oled.print("BPM:");
  if (songBpm == 0) 
    oled.print("---");
  else 
    oled.print(String(songBpm));
  oled.display();
}

void updateServo() {
  servoAngle = map(heartRate, 50, 150, 5, 175);
  servo.write(servoAngle);
}

void myHandler(const char *event, const char *data) {
    StaticJsonDocument<256> doc;
    DeserializationError error = deserializeJson(doc, data);
    if (!error) {
        const char* songName = doc["song_name"]["value"];
        Blynk.virtualWrite(V2, songName);
        songBpm = (int)doc["song_bpm"]["value"];
        updateOLED();
    }
}

// event handler gets calls every time a heart beat is detected
void PulseSensorAmped_data(int BPM, int IBI) {
    beatAvg = BPM;
}

void PulseSensorAmped_lost(void) {}

BLYNK_WRITE(V0) { //mode selector
  currentMode = (Mode)param.asInt();
  updateMode();
}

BLYNK_WRITE(V3) { //music player
  String value = param.asStr();
  if (value == "play") 
    currentPlay = Play;
  else if (value == "stop") 
    currentPlay = Stop;    
  else if (value == "prev") 
    currentPlay = Prev;
  else if (value == "next") 
    currentPlay = Next;   
  Particle.publish("play", (int)currentPlay);
}


void setup() {
  pinMode(PIN_BUTTON, INPUT);
  pinMode(PIN_RED, OUTPUT);
  pinMode(PIN_GREEN, OUTPUT);
  pinMode(PIN_BLUE, OUTPUT);

  analogRead(PIN_PULSE); //bug workaround
  PulseSensorAmped.attach(PIN_PULSE);
  PulseSensorAmped.start();
  servo.attach(PIN_SERVO); 

  Particle.subscribe(System.deviceID() + "/hook-response/initial_state/", 
    myHandler, MY_DEVICES);
  delay(5000); //5 sec

  Serial.begin(9600);
  oled.begin();
  oled.flipVertical(1);
  oled.flipHorizontal(1);

  Blynk.begin(BLYNK_AUTH_TOKEN);
  Blynk.virtualWrite(V2, "");
  updateMode();
}

void loop() {
  unsigned long currMillis = millis();
  if (currMillis - prevMillisPublish >= INTERVAL_PUBLISH) {
    prevMillisPublish = currMillis;
    PulseSensorAmped.process(); //new heart rate
    if (beatAvg > 50 && beatAvg < 200) { //valid
      hrBuffer[bufIndex] = beatAvg; //moving average
      bufIndex = (bufIndex + 1) % BUFFER_SIZE;
      if (count < BUFFER_SIZE) count++;
      int total = 0;
      for (int i = 0; i < count; i++) {
        total += hrBuffer[i];
      }
      heartRate = total/count;

      updateServo();
      Particle.publish("hr", String(heartRate), PRIVATE);
      Particle.publish("initial_state", "", PRIVATE);
    }
  }
  
  int currButtonVal = digitalRead(PIN_BUTTON);
  if (currButtonVal == LOW && prevButtonVal == HIGH){
      getNextMode();
  }
  prevButtonVal = currButtonVal;

  if (currentMode == Sync && currentPlay == Stop){
    Blynk.virtualWrite(V3, "play");
    currentPlay = Play;
  }

  Blynk.run();
}

