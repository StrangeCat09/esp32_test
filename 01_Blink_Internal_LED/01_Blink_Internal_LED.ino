const int ledPin = 8;

void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
}

void loop() {
  digitalWrite(ledPin, !digitalRead(ledPin));
  Serial.println("LED Toggle");
  delay(1000);
}
