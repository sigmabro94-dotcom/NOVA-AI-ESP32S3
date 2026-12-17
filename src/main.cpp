#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <ArduinoJson.h>
#include <time.h>
#include <Preferences.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include <driver/i2s.h>
#include <WiFiManager.h>

// NOVA voice + OLED test firmware for YD ESP32-S3 N16R8.
// OLED: SDA 8 / SCL 18. BACK/NOVA button: GPIO41 -> GND.
// MAX98357A: BCLK 4 / LRC 5 / DIN 6.
// INMP441 (when connected): SCK 4 / WS 5 / SD 7 / L-R GND.
// Mic is optional for boot/UI testing; voice capture needs it connected.
static constexpr int OLED_SDA=8, OLED_SCL=18, BUTTON=41;
static constexpr int I2S_BCLK=4, I2S_WS=5, I2S_DOUT=6, I2S_DIN=7;
static constexpr uint32_t RATE=16000, RECORD_SECONDS=4;
static constexpr char NOVA_VERSION[]="0.2.1";
static constexpr char OTA_URL[]="https://github.com/sigmabro94-dotcom/NOVA-AI-ESP32S3/releases/latest/download/NOVA-voice-ota.bin";
static const char OTA_ROOT_CA[] PROGMEM = R"PEM(
-----BEGIN CERTIFICATE-----
MIICjzCCAhWgAwIBAgIQXIuZxVqUxdJxVt7NiYDMJjAKBggqhkjOPQQDAzCBiDEL
MAkGA1UEBhMCVVMxEzARBgNVBAgTCk5ldyBKZXJzZXkxFDASBgNVBAcTC0plcnNl
eSBDaXR5MR4wHAYDVQQKExVUaGUgVVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNVBAMT
JVVTRVJUcnVzdCBFQ0MgQ2VydGlmaWNhdGlvbiBBdXRob3JpdHkwHhcNMTAwMjAx
MDAwMDAwWhcNMzgwMTE4MjM1OTU5WjCBiDELMAkGA1UEBhMCVVMxEzARBgNVBAgT
Ck5ldyBKZXJzZXkxFDASBgNVBAcTC0plcnNleSBDaXR5MR4wHAYDVQQKExVUaGUg
VVNFUlRSVVNUIE5ldHdvcmsxLjAsBgNVBAMTJVVTRVJUcnVzdCBFQ0MgQ2VydGlm
aWNhdGlvbiBBdXRob3JpdHkwdjAQBgcqhkjOPQIBBgUrgQQAIgNiAAQarFRaqflo
I+d61SRvU8Za2EurxtW20eZzca7dnNYMYf3boIkDuAUU7FfO7l0/4iGzzvfUinng
o4N+LZfQYcTxmdwlkWOrfzCjtHDix6EznPO/LlxTsV+zfTJ/ijTjeXmjQjBAMB0G
A1UdDgQWBBQ64QmG1M8ZwpZ2dEl23OA1xmNjmjAOBgNVHQ8BAf8EBAMCAYYwDwYD
VR0TAQH/BAUwAwEB/zAKBggqhkjOPQQDAwNoADBlAjA2Z6EWCNzklwBBHU6+4WMB
zzuqQhFkoJ2UOQIReVx7Hfpkue4WQrO/isIJxOzksU0CMQDpKmFHjFJKS04YcPbW
RNZu9YO6bVi9JNlWSOrvxKJGgYhqOkbRqZtNyWHa0V1Xahg=
-----END CERTIFICATE-----
)PEM";
static constexpr size_t PCM_BYTES=RATE*RECORD_SECONDS*2;
#define NOVA_BACKEND_URL "http://192.168.1.10:3000/voice"

Adafruit_SH1106G display(128,64,&Wire,-1);
Preferences prefs;
String backendUrl;
bool oledReady=false, audioReady=false;
uint8_t page=0;
uint32_t lastUi=0;
bool buttonDown=false;
uint32_t pressStart=0;

void drawScreen() {
  if(!oledReady) return;
  display.clearDisplay(); display.setTextColor(SH110X_WHITE);
  display.setTextSize(2); display.setCursor(0,0); display.println("NOVA");
  display.drawLine(0,19,127,19,SH110X_WHITE);
  display.setTextSize(1); display.setCursor(0,24);
  if(page==0) {
    display.println("SYSTEM STATUS");
    display.setCursor(0,37); display.println(WiFi.status()==WL_CONNECTED?"Wi-Fi: CONNECTED":"Wi-Fi: OFFLINE");
    display.setCursor(0,49); display.println(audioReady?"I2S: READY":"I2S: NOT READY");
  } else if(page==1) {
    display.println("NETWORK");
    display.setCursor(0,37);
    if(WiFi.status()==WL_CONNECTED) display.println(WiFi.SSID().substring(0,20));
    else display.println("NOVA-Setup portal");
    display.setCursor(0,49);
    if(WiFi.status()==WL_CONNECTED) display.println(WiFi.localIP().toString());
    else display.println("Connect to configure");
  } else if(page==2) {
    display.println("VOICE ASSISTANT");
    display.setCursor(0,37); display.println("Hold button 1 sec");
    display.setCursor(0,49); display.println("Mic required to talk");
  } else {
    display.println("OTA UPDATE");
    display.setCursor(0,37); display.println("Hold 1 sec to update");
    display.setCursor(0,49); display.println(String("Version ")+NOVA_VERSION);
  }
  display.display();
}
void showMessage(const String&a,const String&b="",const String&c="") {
  if(!oledReady)return;
  display.clearDisplay();display.setTextColor(SH110X_WHITE);
  display.setTextSize(2);display.setCursor(0,0);display.println("NOVA");
  display.drawLine(0,19,127,19,SH110X_WHITE);
  display.setTextSize(1);display.setCursor(0,26);display.println(a);
  if(b.length()){display.setCursor(0,39);display.println(b);}
  if(c.length()){display.setCursor(0,51);display.println(c);}
  display.display();
}
void initAudio() {
  i2s_config_t tx={};
  tx.mode=(i2s_mode_t)(I2S_MODE_MASTER|I2S_MODE_TX);
  tx.sample_rate=RATE;tx.bits_per_sample=I2S_BITS_PER_SAMPLE_16BIT;
  tx.channel_format=I2S_CHANNEL_FMT_ONLY_LEFT;tx.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  tx.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1;tx.dma_buf_count=8;tx.dma_buf_len=256;
  tx.use_apll=false;tx.tx_desc_auto_clear=true;tx.fixed_mclk=0;
  i2s_pin_config_t txPins={};txPins.bck_io_num=I2S_BCLK;txPins.ws_io_num=I2S_WS;
  txPins.data_out_num=I2S_DOUT;txPins.data_in_num=I2S_PIN_NO_CHANGE;
  if(i2s_driver_install(I2S_NUM_1,&tx,0,nullptr)!=ESP_OK)return;
  if(i2s_set_pin(I2S_NUM_1,&txPins)!=ESP_OK)return;
  i2s_config_t rx={};
  rx.mode=(i2s_mode_t)(I2S_MODE_SLAVE|I2S_MODE_RX);
  rx.sample_rate=RATE;rx.bits_per_sample=I2S_BITS_PER_SAMPLE_32BIT;
  rx.channel_format=I2S_CHANNEL_FMT_ONLY_LEFT;rx.communication_format=I2S_COMM_FORMAT_STAND_I2S;
  rx.intr_alloc_flags=ESP_INTR_FLAG_LEVEL1;rx.dma_buf_count=8;rx.dma_buf_len=256;
  rx.use_apll=false;rx.tx_desc_auto_clear=false;rx.fixed_mclk=0;
  i2s_pin_config_t rxPins={};rxPins.bck_io_num=I2S_BCLK;rxPins.ws_io_num=I2S_WS;
  rxPins.data_out_num=I2S_PIN_NO_CHANGE;rxPins.data_in_num=I2S_DIN;
  if(i2s_driver_install(I2S_NUM_0,&rx,0,nullptr)!=ESP_OK)return;
  if(i2s_set_pin(I2S_NUM_0,&rxPins)!=ESP_OK)return;
  audioReady=true;
}
void wavHeader(uint8_t*h,uint32_t n) {
  memcpy(h,"RIFF",4);uint32_t riff=36+n;memcpy(h+4,&riff,4);
  memcpy(h+8,"WAVEfmt ",8);uint32_t sub=16;memcpy(h+16,&sub,4);
  uint16_t pcm=1,ch=1,bits=16;memcpy(h+20,&pcm,2);memcpy(h+22,&ch,2);
  uint32_t rate=RATE,br=rate*2;uint16_t align=2;
  memcpy(h+24,&rate,4);memcpy(h+28,&br,4);memcpy(h+32,&align,2);
  memcpy(h+34,&bits,2);memcpy(h+36,"data",4);memcpy(h+40,&n,4);
}
bool voiceRequest() {
  if(!audioReady){showMessage("Audio init failed","Check I2S wiring");return false;}
  if(WiFi.status()!=WL_CONNECTED){showMessage("Wi-Fi offline","Configure NOVA-Setup");return false;}
  if(backendUrl.length()==0 || backendUrl=="http://192.168.1.10:3000/voice"){
    showMessage("Backend not set","Edit NOVA_BACKEND_URL");return false;
  }
  uint8_t*pcm=(uint8_t*)ps_malloc(PCM_BYTES);if(!pcm)pcm=(uint8_t*)malloc(PCM_BYTES);
  if(!pcm){showMessage("RAM allocation","failed");return false;}
  showMessage("Listening...","Speak after mic","is connected");
  int32_t raw[512];size_t got=0;uint8_t silence[1024]={0};uint32_t start=millis();
  while(millis()-start<RECORD_SECONDS*1000UL && got<PCM_BYTES){
    size_t written=0;i2s_write(I2S_NUM_1,silence,sizeof(silence),&written,portMAX_DELAY);
    size_t bytes=0;
    if(i2s_read(I2S_NUM_0,raw,sizeof(raw),&bytes,20/portTICK_PERIOD_MS)==ESP_OK){
      int samples=bytes/4;
      for(int i=0;i<samples&&got+2<=PCM_BYTES;i++){
        int32_t s=raw[i]>>16;if(s>32767)s=32767;if(s< -32768)s= -32768;
        int16_t v=(int16_t)s;memcpy(pcm+got,&v,2);got+=2;
      }
    }
    delay(1);
  }
  if(got<PCM_BYTES)memset(pcm+got,0,PCM_BYTES-got);
  const String boundary="----NOVAESP32Boundary7MA4YWxk";
  uint8_t wh[44];wavHeader(wh,PCM_BYTES);
  // Correct multipart field quoting: no literal backslashes are sent.
  String pre="--"+boundary+"\r\nContent-Disposition: form-data; name=\"audio\"; filename=\"voice.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
  String post="\r\n--"+boundary+"--\r\n";
  size_t total=pre.length()+44+PCM_BYTES+post.length();
  uint8_t*body=(uint8_t*)ps_malloc(total);if(!body)body=(uint8_t*)malloc(total);
  if(!body){free(pcm);showMessage("Upload memory","error");return false;}
  size_t pos=0;memcpy(body+pos,pre.c_str(),pre.length());pos+=pre.length();
  memcpy(body+pos,wh,44);pos+=44;memcpy(body+pos,pcm,PCM_BYTES);pos+=PCM_BYTES;
  memcpy(body+pos,post.c_str(),post.length());free(pcm);
  HTTPClient http;WiFiClientSecure secure;secure.setInsecure();
  http.setTimeout(60000);http.setReuse(false);
  if(backendUrl.startsWith("https://"))http.begin(secure,backendUrl);else http.begin(backendUrl);
  http.addHeader("Content-Type","multipart/form-data; boundary="+boundary);
  showMessage("Thinking...","Contacting backend");
  int code=http.POST(body,total);free(body);
  if(code!=200){showMessage("AI request failed",String("HTTP ")+code);http.end();return false;}
  WiFiClient*stream=http.getStreamPtr();uint8_t h[44];size_t have=0;uint32_t started=millis();
  while(have<44&&millis()-started<10000){if(stream->available())h[have++]=stream->read();else delay(2);}
  if(have<44||memcmp(h,"RIFF",4)!=0){showMessage("Invalid audio reply");http.end();return false;}
  uint32_t rate=0;memcpy(&rate,h+24,4);uint16_t bits=0;memcpy(&bits,h+34,2);
  if(bits!=16||rate<8000||rate>48000)rate=24000;
  i2s_set_clk(I2S_NUM_1,rate,I2S_BITS_PER_SAMPLE_16BIT,I2S_CHANNEL_MONO);
  showMessage("NOVA says...");
  uint8_t out[1024];uint32_t last=millis();
  while((http.connected()||stream->available())&&millis()-last<120000){
    int n=stream->readBytes(out,sizeof(out));
    if(n>0){size_t w=0;i2s_write(I2S_NUM_1,out,n,&w,portMAX_DELAY);last=millis();}
    else delay(2);
  }
  i2s_set_clk(I2S_NUM_1,RATE,I2S_BITS_PER_SAMPLE_16BIT,I2S_CHANNEL_MONO);
  http.end();showMessage("Voice complete","Tap for next page");return true;
}
bool fetchLatestRelease(String &version, String &binaryUrl, WiFiClientSecure &client) {
  HTTPClient check;
  const char *api="https://api.github.com/repos/sigmabro94-dotcom/NOVA-AI-ESP32S3/releases/latest";
  if(!check.begin(client,api)) return false;
  check.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  check.addHeader("Accept","application/vnd.github+json");
  check.addHeader("User-Agent","NOVA-ESP32");
  int code=check.GET();
  if(code!=HTTP_CODE_OK){Serial.printf("OTA release API HTTP %d\n",code);check.end();return false;}
  DynamicJsonDocument doc(8192);
  DeserializationError err=deserializeJson(doc,check.getStream());
  if(err){Serial.printf("OTA JSON: %s\n",err.c_str());check.end();return false;}
  version=doc["tag_name"].as<String>();
  JsonArray assets=doc["assets"].as<JsonArray>();
  for(JsonObject asset:assets){
    if(asset["name"]=="NOVA-voice-ota.bin"){
      binaryUrl=asset["browser_download_url"].as<String>();
      break;
    }
  }
  check.end();
  return version.length()>0 && binaryUrl.startsWith("https://");
}
void performOTA() {
  if(WiFi.status()!=WL_CONNECTED){showMessage("OTA unavailable","Connect Wi-Fi first");delay(1800);drawScreen();return;}
  showMessage("Syncing secure time","Please wait...");
  configTime(0,0,"pool.ntp.org","time.google.com");
  time_t now=0;uint32_t waitStart=millis();
  while(now<1700000000 && millis()-waitStart<15000){delay(250);time(&now);}
  if(now<1700000000){showMessage("Time sync failed","Check internet");delay(2200);drawScreen();return;}
  WiFiClientSecure client;
  client.setCACert(OTA_ROOT_CA);
  showMessage("Checking release...","NOVA v"+String(NOVA_VERSION));
  String latestVersion,binaryUrl;
  if(!fetchLatestRelease(latestVersion,binaryUrl,client)){
    showMessage("OTA check failed","TLS/API/release error");delay(2500);drawScreen();return;
  }
  String current=String("v")+NOVA_VERSION;
  if(latestVersion==current){
    showMessage("Already latest",latestVersion);delay(2000);drawScreen();return;
  }
  showMessage("Downloading update",latestVersion);
  HTTPUpdate updater(60000);
  updater.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
  updater.rebootOnUpdate(true);
  t_httpUpdate_return result=updater.update(client,binaryUrl,NOVA_VERSION);
  if(result==HTTP_UPDATE_FAILED){
    showMessage("OTA failed",updater.getLastErrorString().substring(0,20));
    delay(3000);drawScreen();
  } else if(result==HTTP_UPDATE_NO_UPDATES){
    showMessage("Already latest",latestVersion);delay(2000);drawScreen();
  }
}

void setup() {
  Serial.begin(115200);pinMode(BUTTON,INPUT_PULLUP);
  Wire.begin(OLED_SDA,OLED_SCL);Wire.setClock(100000);
  uint8_t addr=0;
  for(uint8_t a:{(uint8_t)0x3C,(uint8_t)0x3D}){Wire.beginTransmission(a);if(Wire.endTransmission()==0){addr=a;break;}}
  if(addr)oledReady=display.begin(addr,true);
  if(oledReady)showMessage("Booting NOVA...");
  prefs.begin("nova",false);backendUrl=prefs.getString("backend",NOVA_BACKEND_URL);
  initAudio();
  // Start Wi-Fi cleanly and keep the setup portal available until credentials are saved.
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFiManager wm;
  wm.setConnectTimeout(12);
  wm.setConfigPortalTimeout(0); // Do not silently close NOVA-Setup after 3 minutes.
  wm.setWiFiAutoReconnect(true);
  showMessage("Wi-Fi setup","Join NOVA-Setup","Portal stays active");
  bool connected=wm.autoConnect("NOVA-Setup");
  if(connected) {
    Serial.print("Wi-Fi connected: ");
    Serial.println(WiFi.localIP());
  } else {
    // Defensive fallback: keep a visible setup AP even if WiFiManager exits unexpectedly.
    WiFi.mode(WIFI_AP);
    WiFi.softAP("NOVA-Setup");
    Serial.print("Fallback AP IP: ");
    Serial.println(WiFi.softAPIP());
  }
  Serial.printf("OLED=%s I2S=%s WiFi=%s\n",oledReady?"OK":"NO",audioReady?"READY":"FAILED",connected?"CONNECTED":"OFFLINE");
  page=0;drawScreen();
}
void loop() {
  bool down=digitalRead(BUTTON)==LOW;
  if(down&&!buttonDown){buttonDown=true;pressStart=millis();}
  if(!down&&buttonDown){
    buttonDown=false;uint32_t held=millis()-pressStart;
    if(held>=1000){if(page==3)performOTA();else if(page==2)voiceRequest();else {showMessage("Hold on Voice","or OTA page");delay(1200);drawScreen();}}
    else {page=(page+1)%4;drawScreen();}
  }
  if(millis()-lastUi>2000){lastUi=millis();if(page==0)drawScreen();}
  delay(8);
}
