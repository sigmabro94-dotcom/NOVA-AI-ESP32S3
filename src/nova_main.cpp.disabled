#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <driver/i2s.h>
#include <WiFiManager.h>

// NOVA AI v1.0 — YD ESP32-S3 N16R8
// OLED: SDA 8 / SCL 18; button: GPIO38 -> GND
// MAX98357A: BCLK 4 / LRC 5 / DIN 6
// INMP441: SCK 4 / WS 5 / SD 7; L/R -> GND (left channel)
// Shared-clock RX-slave/TX-master arrangement is a hardware assumption; verify on your board.

static constexpr int PIN_OLED_SDA=8, PIN_OLED_SCL=18, PIN_BUTTON=38;
static constexpr int PIN_I2S_BCLK=4, PIN_I2S_WS=5, PIN_I2S_DOUT=6, PIN_I2S_DIN=7;
static constexpr uint32_t SAMPLE_RATE=16000;
static constexpr uint32_t RECORD_SECONDS=4;
static constexpr size_t PCM_BYTES=SAMPLE_RATE*RECORD_SECONDS*2;
Adafruit_SH1106G display(128,64,&Wire,-1);
Preferences prefs;
// Replace this with the reachable /voice URL of your deployed backend.
#define NOVA_BACKEND_URL "http://192.168.1.10:3000/voice"
String backendUrl;
bool oledReady=false, audioReady=false;
String statusText="Starting NOVA";

void screen(const String &a,const String &b="",const String &c="") {
  if(!oledReady) return;
  display.clearDisplay(); display.setTextColor(SH110X_WHITE);
  display.setTextSize(2); display.setCursor(0,0); display.println("NOVA");
  display.drawLine(0,19,127,19,SH110X_WHITE);
  display.setTextSize(1); display.setCursor(0,25); display.println(a);
  if(b.length()){display.setCursor(0,38);display.println(b);}
  if(c.length()){display.setCursor(0,50);display.println(c);}
  display.display();
}
void initAudio() {
  i2s_config_t tx={};
  tx.mode=(i2s_mode_t)(I2S_MODE_MASTER|I2S_MODE_TX);
  tx.sample_rate=SAMPLE_RATE; tx.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  tx.channel_format=I2S_CHANNEL_FMT_ONLY_LEFT; tx.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  tx.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1; tx.dma_buf_count=8; tx.dma_buf_len=256;
  tx.use_apll=false; tx.tx_desc_auto_clear=true; tx.fixed_mclk=0;
  i2s_pin_config_t txPins={}; txPins.bck_io_num=PIN_I2S_BCLK; txPins.ws_io_num=PIN_I2S_WS;
  txPins.data_out_num=PIN_I2S_DOUT; txPins.data_in_num=I2S_PIN_NO_CHANGE;
  if(i2s_driver_install(I2S_NUM_1,&tx,0,nullptr)!=ESP_OK) return;
  if(i2s_set_pin(I2S_NUM_1,&txPins)!=ESP_OK) return;

  i2s_config_t rx={};
  rx.mode=(i2s_mode_t)(I2S_MODE_SLAVE|I2S_MODE_RX);
  rx.sample_rate=SAMPLE_RATE; rx.bits_per_sample=I2S_BITS_PER_SAMPLE_32BIT;
  rx.channel_format=I2S_CHANNEL_FMT_ONLY_LEFT; rx.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  rx.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1; rx.dma_buf_count=8; rx.dma_buf_len=256;
  rx.use_apll=false; rx.tx_desc_auto_clear=false; rx.fixed_mclk=0;
  i2s_pin_config_t rxPins={}; rxPins.bck_io_num=PIN_I2S_BCLK; rxPins.ws_io_num=PIN_I2S_WS;
  rxPins.data_out_num=I2S_PIN_NO_CHANGE; rxPins.data_in_num=PIN_I2S_DIN;
  if(i2s_driver_install(I2S_NUM_0,&rx,0,nullptr)!=ESP_OK) return;
  if(i2s_set_pin(I2S_NUM_0,&rxPins)!=ESP_OK) return;
  audioReady=true;
}
void addWavHeader(uint8_t *h,uint32_t dataBytes) {
  memcpy(h,"RIFF",4); uint32_t riff=36+dataBytes; memcpy(h+4,&riff,4);
  memcpy(h+8,"WAVEfmt ",8); uint32_t sub=16; memcpy(h+16,&sub,4);
  uint16_t pcm=1,channels=1,bits=16; memcpy(h+20,&pcm,2); memcpy(h+22,&channels,2);
  uint32_t rate=SAMPLE_RATE,byteRate=rate*2; uint16_t align=2;
  memcpy(h+24,&rate,4); memcpy(h+28,&byteRate,4); memcpy(h+32,&align,2); memcpy(h+34,&bits,2);
  memcpy(h+36,"data",4); memcpy(h+40,&dataBytes,4);
}
bool recordAndSend() {
  if(WiFi.status()!=WL_CONNECTED || backendUrl.length()==0 || !audioReady) {
    screen("Connect Wi-Fi /","set backend URL"); return false;
  }
  uint8_t *pcm=(uint8_t*)ps_malloc(PCM_BYTES);
  if(!pcm) pcm=(uint8_t*)malloc(PCM_BYTES);
  if(!pcm){screen("Not enough RAM");return false;}
  screen("Listening...","Speak now");
  int32_t raw[512]; size_t got=0; uint8_t silence[1024]={0};
  const uint32_t start=millis();
  while(millis()-start<RECORD_SECONDS*1000UL && got<PCM_BYTES) {
    size_t written=0; i2s_write(I2S_NUM_1,silence,sizeof(silence),&written,portMAX_DELAY);
    size_t bytes=0;
    if(i2s_read(I2S_NUM_0,raw,sizeof(raw),&bytes,20/portTICK_PERIOD_MS)==ESP_OK) {
      int samples=bytes/4;
      for(int i=0;i<samples && got+2<=PCM_BYTES;i++) {
        int32_t s=raw[i]>>16; if(s>32767)s=32767;if(s<-32768)s=-32768;
        int16_t v=(int16_t)s; memcpy(pcm+got,&v,2); got+=2;
      }
    }
    delay(1);
  }
  if(got<PCM_BYTES) memset(pcm+got,0,PCM_BYTES-got);
  const String boundary="----NOVAESP32Boundary7MA4YWxk";
  uint8_t wavHeader[44]; addWavHeader(wavHeader,PCM_BYTES);
  String pre = "--" + boundary + "\r\n"
    "Content-Disposition: form-data; name=\\\"audio\\\"; filename=\\\"voice.wav\\\"\r\n"
    "Content-Type: audio/wav\r\n"
    "\r\n";
  String post = "\r\n--" + boundary + "--\r\n";
  size_t total=pre.length()+44+PCM_BYTES+post.length();
  uint8_t *body=(uint8_t*)ps_malloc(total);
  if(!body) body=(uint8_t*)malloc(total);
  if(!body){free(pcm);screen("Upload memory","error");return false;}
  size_t pos=0; memcpy(body+pos,pre.c_str(),pre.length());pos+=pre.length();
  memcpy(body+pos,wavHeader,44);pos+=44;memcpy(body+pos,pcm,PCM_BYTES);pos+=PCM_BYTES;
  memcpy(body+pos,post.c_str(),post.length());
  free(pcm);
  HTTPClient http; WiFiClientSecure secure; secure.setInsecure();
  const bool tls=backendUrl.startsWith("https://");
  http.setTimeout(60000); http.setReuse(false);
  if(tls) http.begin(secure,backendUrl); else http.begin(backendUrl);
  http.addHeader("Content-Type","multipart/form-data; boundary="+boundary);
  screen("Thinking...","Connecting to AI");
  int code=http.POST(body,total); free(body);
  if(code!=200){screen("AI request failed",String("HTTP ")+code);http.end();return false;}
  WiFiClient *stream=http.getStreamPtr();
  uint8_t header[44]; size_t have=0; uint32_t started=millis();
  while(have<44 && millis()-started<10000) { if(stream->available()) header[have++]=stream->read(); else delay(2); }
  if(have<44 || memcmp(header,"RIFF",4)!=0){screen("Bad audio reply");http.end();return false;}
  uint32_t rate=0;memcpy(&rate,header+24,4);
  uint16_t bits=0;memcpy(&bits,header+34,2);
  if(bits!=16 || rate<8000 || rate>48000) rate=24000;
  i2s_set_clk(I2S_NUM_1,rate,I2S_BITS_PER_SAMPLE_16BIT,I2S_CHANNEL_MONO);
  screen("NOVA says...");
  uint8_t out[1024]; uint32_t last=millis();
  while((http.connected() || stream->available()) && millis()-last<120000) {
    int n=stream->readBytes(out,sizeof(out));
    if(n>0){size_t w=0;i2s_write(I2S_NUM_1,out,n,&w,portMAX_DELAY);last=millis();}
    else delay(2);
  }
  i2s_set_clk(I2S_NUM_1,SAMPLE_RATE,I2S_BITS_PER_SAMPLE_16BIT,I2S_CHANNEL_MONO);
  http.end();screen("Ready","Tap button to talk");return true;
}
void setup() {
  Serial.begin(115200); pinMode(PIN_BUTTON,INPUT_PULLUP);
  Wire.begin(PIN_OLED_SDA,PIN_OLED_SCL);
  Wire.setClock(100000);
  // Scan the two common I2C OLED addresses without changing the user's wiring.
  uint8_t oledAddress = 0;
  for (uint8_t addr : { (uint8_t)0x3C, (uint8_t)0x3D }) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) { oledAddress = addr; break; }
  }
  Serial.printf("OLED I2C scan: SDA=%d SCL=%d address=0x%02X\\n",
                PIN_OLED_SDA, PIN_OLED_SCL, oledAddress);
  if (oledAddress != 0) {
    oledReady = display.begin(oledAddress, true);
    Serial.printf("SH1106 init: %s\\n", oledReady ? "OK" : "FAILED");
    if (oledReady) screen("Booting...");
  } else {
    oledReady = false;
    Serial.println("No I2C device found at 0x3C or 0x3D; check OLED power/connector, not GPIO mapping.");
  }
  prefs.begin("nova",false); backendUrl=prefs.getString("backend",NOVA_BACKEND_URL);
  initAudio();
  WiFiManager wm; wm.setConfigPortalTimeout(180);
  screen("Wi-Fi setup","Connect to NOVA-Setup");
  bool connected=wm.autoConnect("NOVA-Setup");
  if(connected) {screen("Wi-Fi connected",WiFi.localIP().toString());}
  else screen("Wi-Fi portal","Restart to retry");
  if(backendUrl.length()==0) Serial.println("Set backend URL in Preferences key 'backend' or update backendUrl in firmware.");
  Serial.println("NOVA ready. Button starts a 4-second voice capture.");
  screen(audioReady?"Ready":"Audio init failed","Tap button to talk");
}
void loop() {
  static bool wasDown=false; bool down=digitalRead(PIN_BUTTON)==LOW;
  if(down && !wasDown){delay(35);if(digitalRead(PIN_BUTTON)==LOW)recordAndSend();}
  wasDown=down;delay(10);
}
