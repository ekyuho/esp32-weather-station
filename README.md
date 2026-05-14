# ESP32 Weather Station

Waveshare ESP32-C6 기반의 간단한 기상청 날씨 표시 예제입니다.

이 프로젝트는 대한민국 기상청 공공데이터포털 API를 사용하여 10분 주기로 다음 정보를 가져옵니다.

- 현재 기온
- 오늘 비가 올 가능성
- 오늘 최대 강수확률
- 비 예보가 있는 경우 첫 예상 시각

현재 예제는 Arduino IDE의 Serial Monitor 출력 기준입니다. Waveshare ESP32-C6 LCD 보드를 사용하는 경우 `showStatus()` 함수 안의 Serial 출력부를 LCD 출력 코드로 교체하면 됩니다.

## Hardware

- Waveshare ESP32-C6 계열 보드
- Wi-Fi 연결 환경
- 선택: Waveshare ESP32-C6 LCD / Touch LCD 보드

## Arduino IDE 설정

Boards Manager에서 Espressif ESP32 Arduino core를 설치합니다.

권장 설정:

```text
Board: ESP32C6 Dev Module
USB CDC On Boot: Enabled
Upload Speed: 921600 또는 460800
```

## Required Libraries

Arduino Library Manager에서 설치합니다.

```text
ArduinoJson
```

## 기상청 API 준비

공공데이터포털에서 다음 API를 활용신청합니다.

```text
기상청_단기예보 조회서비스
```

코드의 아래 항목을 수정합니다.

```cpp
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";
const char* KMA_SERVICE_KEY = "YOUR_ENCODED_SERVICE_KEY";
```

`KMA_SERVICE_KEY`는 공공데이터포털에서 제공하는 **인코딩된 인증키** 사용을 권장합니다.

## 위치 설정

코드 상단의 위도/경도를 원하는 위치로 수정합니다.

```cpp
const double TARGET_LAT = 37.5665;
const double TARGET_LON = 126.9780;
```

프로그램 내부에서 기상청 격자 좌표 `nx`, `ny`로 변환합니다.

## 동작 방식

- 현재 기온: `getUltraSrtNcst`의 `T1H` 사용
- 오늘 비 여부: `getVilageFcst`의 `PTY`, `POP` 사용
- 10분마다 API 재조회
- `PTY`가 비/비눈/소나기 계열이거나 `POP`가 기준값 이상이면 비 가능성 있음으로 표시

기본 강수확률 기준값은 60%입니다.

```cpp
const int POP_THRESHOLD = 60;
```

## 실행

Arduino IDE에서 `esp32-weather-station/esp32-weather-station.ino`를 열고 보드에 업로드합니다.

Serial Monitor를 115200 baud로 열면 다음과 같은 출력이 표시됩니다.

```text
====================================
업데이트: 2026-05-15 10:20:01
격자 nx,ny: 60, 127
현재 기온: 21.3 C
오늘 비: 가능성 낮음
오늘 최대 강수확률 POP: 20 %
====================================
```

## LCD 표시 연결

LCD 출력은 보드 모델마다 초기화 코드와 핀이 다르므로, Waveshare에서 제공하는 해당 보드의 LCD 예제를 먼저 동작시킨 뒤 `showStatus()` 함수 안의 출력부만 교체하는 방식을 권장합니다.

예시:

```cpp
gfx->fillScreen(BLACK);
gfx->setCursor(10, 20);
gfx->printf("Temp %.1f C", w.tempC);
gfx->setCursor(10, 60);
gfx->printf("Rain: %s", w.rainLikely ? "YES" : "NO");
```

## Security note

공개 GitHub repo에는 Wi-Fi 비밀번호와 기상청 API 인증키를 직접 커밋하지 마십시오. 실제 운영 시에는 별도 `secrets.h`를 만들고 `.gitignore`에 등록하는 방식을 권장합니다.
