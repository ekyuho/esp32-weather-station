#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <math.h>

// ===========================================================
// User configuration
// ===========================================================

const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";

// Use the encoded service key from data.go.kr.
// Do not commit a real key to a public repository.
const char* KMA_SERVICE_KEY = "YOUR_ENCODED_SERVICE_KEY";

// Target location in latitude/longitude.
// Example: Seoul City Hall.
const double TARGET_LAT = 37.5665;
const double TARGET_LON = 126.9780;

// If POP is equal to or greater than this value, treat today as rainy.
const int POP_THRESHOLD = 60;

// 10 minutes
const unsigned long FETCH_INTERVAL_MS = 10UL * 60UL * 1000UL;

// ===========================================================

struct GridXY {
  int nx;
  int ny;
};

struct WeatherStatus {
  bool ok = false;
  float tempC = NAN;
  bool tempValid = false;

  bool rainCodeFound = false;
  bool rainLikely = false;
  int maxPOP = -1;
  String firstRainTime = "";

  String updated = "";
  String error = "";
};

GridXY grid;
unsigned long lastFetch = 0;
bool firstRun = true;

// Convert latitude/longitude to Korea Meteorological Administration grid.
GridXY latLonToGrid(double lat, double lon) {
  const double RE = 6371.00877;
  const double GRID = 5.0;
  const double SLAT1 = 30.0;
  const double SLAT2 = 60.0;
  const double OLON = 126.0;
  const double OLAT = 38.0;
  const double XO = 43.0;
  const double YO = 136.0;

  const double DEGRAD = M_PI / 180.0;
  double re = RE / GRID;
  double slat1 = SLAT1 * DEGRAD;
  double slat2 = SLAT2 * DEGRAD;
  double olon = OLON * DEGRAD;
  double olat = OLAT * DEGRAD;

  double sn = tan(M_PI * 0.25 + slat2 * 0.5) / tan(M_PI * 0.25 + slat1 * 0.5);
  sn = log(cos(slat1) / cos(slat2)) / log(sn);

  double sf = tan(M_PI * 0.25 + slat1 * 0.5);
  sf = pow(sf, sn) * cos(slat1) / sn;

  double ro = tan(M_PI * 0.25 + olat * 0.5);
  ro = re * sf / pow(ro, sn);

  double ra = tan(M_PI * 0.25 + lat * DEGRAD * 0.5);
  ra = re * sf / pow(ra, sn);

  double theta = lon * DEGRAD - olon;
  if (theta > M_PI) theta -= 2.0 * M_PI;
  if (theta < -M_PI) theta += 2.0 * M_PI;
  theta *= sn;

  GridXY out;
  out.nx = (int)floor(ra * sin(theta) + XO + 0.5);
  out.ny = (int)floor(ro - ra * cos(theta) + YO + 0.5);
  return out;
}

bool getKST(struct tm* t) {
  return getLocalTime(t, 5000);
}

String fmtDate(const struct tm& t) {
  char buf[9];
  strftime(buf, sizeof(buf), "%Y%m%d", &t);
  return String(buf);
}

String nowText() {
  struct tm t;
  if (!getKST(&t)) return "time unknown";
  char buf[32];
  strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
  return String(buf);
}

// Ultra-short-term current observation is usually hourly.
// Use the previous hour if the current minute is before 45.
void getUltraSrtNcstBase(String& baseDate, String& baseTime) {
  struct tm t;
  getKST(&t);

  time_t tt = mktime(&t);
  if (t.tm_min < 45) {
    tt -= 3600;
  }

  struct tm b;
  localtime_r(&tt, &b);

  baseDate = fmtDate(b);

  char tb[5];
  snprintf(tb, sizeof(tb), "%02d00", b.tm_hour);
  baseTime = String(tb);
}

// Village forecast base times: 02, 05, 08, 11, 14, 17, 20, 23 KST.
// Subtract 20 minutes to avoid requesting before the API data is ready.
void getVilageFcstBase(String& baseDate, String& baseTime) {
  struct tm t;
  getKST(&t);

  time_t tt = mktime(&t);
  tt -= 20 * 60;

  struct tm b;
  localtime_r(&tt, &b);

  int hours[] = {2, 5, 8, 11, 14, 17, 20, 23};
  int selected = -1;

  for (int i = 0; i < 8; i++) {
    if (b.tm_hour >= hours[i]) selected = hours[i];
  }

  if (selected < 0) {
    tt -= 24 * 3600;
    localtime_r(&tt, &b);
    selected = 23;
  }

  baseDate = fmtDate(b);

  char tb[5];
  snprintf(tb, sizeof(tb), "%02d00", selected);
  baseTime = String(tb);
}

bool httpGet(const String& url, String& payload, String& err) {
  HTTPClient http;
  http.setTimeout(12000);

  if (!http.begin(url)) {
    err = "http.begin failed";
    return false;
  }

  int code = http.GET();

  if (code != HTTP_CODE_OK) {
    err = "HTTP error code: " + String(code);
    http.end();
    return false;
  }

  payload = http.getString();
  http.end();
  return true;
}

String makeKmaUrl(const String& endpoint,
                  const String& baseDate,
                  const String& baseTime,
                  int numRows) {
  String url = "http://apis.data.go.kr/1360000/VilageFcstInfoService_2.0/";
  url += endpoint;
  url += "?serviceKey=";
  url += KMA_SERVICE_KEY;
  url += "&pageNo=1";
  url += "&numOfRows=" + String(numRows);
  url += "&dataType=JSON";
  url += "&base_date=" + baseDate;
  url += "&base_time=" + baseTime;
  url += "&nx=" + String(grid.nx);
  url += "&ny=" + String(grid.ny);
  return url;
}

bool fetchCurrentTemp(float& tempC, String& err) {
  String baseDate, baseTime;
  getUltraSrtNcstBase(baseDate, baseTime);

  String url = makeKmaUrl("getUltraSrtNcst", baseDate, baseTime, 100);
  String payload;

  if (!httpGet(url, payload, err)) return false;

  DynamicJsonDocument doc(32768);
  DeserializationError jsonErr = deserializeJson(doc, payload);
  if (jsonErr) {
    err = "JSON parse error in current temp: ";
    err += jsonErr.c_str();
    return false;
  }

  const char* resultCode = doc["response"]["header"]["resultCode"] | "";
  if (String(resultCode) != "00") {
    err = "KMA current temp resultCode: ";
    err += resultCode;
    err += " ";
    err += (const char*)(doc["response"]["header"]["resultMsg"] | "");
    return false;
  }

  JsonArray items = doc["response"]["body"]["items"]["item"].as<JsonArray>();

  for (JsonObject item : items) {
    const char* category = item["category"] | "";
    if (String(category) == "T1H") {
      tempC = String((const char*)item["obsrValue"]).toFloat();
      return true;
    }
  }

  err = "T1H not found";
  return false;
}

bool isRainLikePTY(int pty) {
  // Common KMA village forecast PTY codes:
  // 0 none, 1 rain, 2 rain/snow, 3 snow, 4 shower.
  // Additional precipitation codes are treated as rain-like for safety.
  return (pty == 1 || pty == 2 || pty == 4 || pty == 5 || pty == 6);
}

String hhmmToText(const String& hhmm) {
  if (hhmm.length() < 4) return hhmm;
  return hhmm.substring(0, 2) + ":" + hhmm.substring(2, 4);
}

bool fetchTodayRain(bool& rainCodeFound,
                    int& maxPOP,
                    String& firstRainTime,
                    String& err) {
  String baseDate, baseTime;
  getVilageFcstBase(baseDate, baseTime);

  String url = makeKmaUrl("getVilageFcst", baseDate, baseTime, 1000);
  String payload;

  if (!httpGet(url, payload, err)) return false;

  DynamicJsonDocument doc(90000);
  DeserializationError jsonErr = deserializeJson(doc, payload);
  if (jsonErr) {
    err = "JSON parse error in forecast: ";
    err += jsonErr.c_str();
    return false;
  }

  const char* resultCode = doc["response"]["header"]["resultCode"] | "";
  if (String(resultCode) != "00") {
    err = "KMA forecast resultCode: ";
    err += resultCode;
    err += " ";
    err += (const char*)(doc["response"]["header"]["resultMsg"] | "");
    return false;
  }

  struct tm t;
  getKST(&t);
  String today = fmtDate(t);

  JsonArray items = doc["response"]["body"]["items"]["item"].as<JsonArray>();

  rainCodeFound = false;
  maxPOP = -1;
  firstRainTime = "";

  for (JsonObject item : items) {
    String fcstDate = item["fcstDate"] | "";
    if (fcstDate != today) continue;

    String category = item["category"] | "";
    String fcstTime = item["fcstTime"] | "";
    String value = item["fcstValue"] | "";

    if (category == "POP") {
      int pop = value.toInt();
      if (pop > maxPOP) maxPOP = pop;
    }

    if (category == "PTY") {
      int pty = value.toInt();
      if (isRainLikePTY(pty)) {
        rainCodeFound = true;
        if (firstRainTime == "") {
          firstRainTime = hhmmToText(fcstTime);
        }
      }
    }
  }

  return true;
}

void showStatus(const WeatherStatus& w) {
  Serial.println();
  Serial.println("====================================");

  if (!w.ok) {
    Serial.println("[KMA data error]");
    Serial.println(w.error);
    Serial.println("====================================");
    return;
  }

  Serial.print("Updated: ");
  Serial.println(w.updated);

  Serial.print("Grid nx,ny: ");
  Serial.print(grid.nx);
  Serial.print(", ");
  Serial.println(grid.ny);

  Serial.print("Current temperature: ");
  if (w.tempValid) {
    Serial.print(w.tempC, 1);
    Serial.println(" C");
  } else {
    Serial.println("unknown");
  }

  Serial.print("Rain today: ");
  Serial.println(w.rainLikely ? "likely" : "unlikely");

  Serial.print("Max POP today: ");
  if (w.maxPOP >= 0) {
    Serial.print(w.maxPOP);
    Serial.println(" %");
  } else {
    Serial.println("unknown");
  }

  if (w.rainCodeFound && w.firstRainTime.length() > 0) {
    Serial.print("First rain forecast time: ");
    Serial.println(w.firstRainTime);
  }

  Serial.println("====================================");

  // For LCD-enabled Waveshare ESP32-C6 boards, replace the Serial output
  // in this function with the display code from the Waveshare example.
}

WeatherStatus updateWeather() {
  WeatherStatus w;
  w.updated = nowText();

  String err1, err2;

  float temp;
  if (fetchCurrentTemp(temp, err1)) {
    w.tempC = temp;
    w.tempValid = true;
  } else {
    w.tempValid = false;
  }

  bool rainCodeFound;
  int maxPOP;
  String firstRainTime;

  bool rainOk = fetchTodayRain(rainCodeFound, maxPOP, firstRainTime, err2);

  if (!w.tempValid && !rainOk) {
    w.ok = false;
    w.error = "current temp error: " + err1 + "\nforecast error: " + err2;
    return w;
  }

  w.ok = true;
  w.rainCodeFound = rainOk ? rainCodeFound : false;
  w.maxPOP = rainOk ? maxPOP : -1;
  w.firstRainTime = rainOk ? firstRainTime : "";

  // Rain decision:
  // 1. Any rain-like PTY code means likely rain.
  // 2. If PTY does not indicate rain, POP above threshold also means likely rain.
  w.rainLikely = w.rainCodeFound || (w.maxPOP >= POP_THRESHOLD);

  if (!w.tempValid) {
    w.error += "current temp error: " + err1 + "\n";
  }
  if (!rainOk) {
    w.error += "forecast error: " + err2 + "\n";
  }

  return w;
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("Waveshare ESP32-C6 KMA Weather Station");

  grid = latLonToGrid(TARGET_LAT, TARGET_LON);

  Serial.print("Target lat/lon: ");
  Serial.print(TARGET_LAT, 6);
  Serial.print(", ");
  Serial.println(TARGET_LON, 6);

  Serial.print("KMA grid nx,ny: ");
  Serial.print(grid.nx);
  Serial.print(", ");
  Serial.println(grid.ny);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("Connecting WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println();
  Serial.print("WiFi connected. IP: ");
  Serial.println(WiFi.localIP());

  // KST = UTC+9. No daylight saving time in Korea.
  configTime(9 * 3600, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");

  struct tm t;
  if (!getKST(&t)) {
    Serial.println("NTP time sync failed. Weather API may fail.");
  } else {
    Serial.print("Time synced: ");
    Serial.println(nowText());
  }
}

void loop() {
  if (firstRun || millis() - lastFetch >= FETCH_INTERVAL_MS) {
    firstRun = false;
    lastFetch = millis();

    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi disconnected. Reconnecting...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASS);
      delay(3000);
    }

    WeatherStatus w = updateWeather();
    showStatus(w);
  }

  delay(1000);
}
