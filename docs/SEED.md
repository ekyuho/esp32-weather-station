# SEED 문서: ESP32-C6 Weather Station

## 0. 문서 개요

본 문서는 `esp32-weather-station` 개발 작업을 SEED 형태로 정리한 것이다.

여기서 SEED는 다음과 같은 구조로 사용한다.

| 구분 | 의미 | 본 문서에서의 역할 |
|---|---|---|
| S | Structured | 문제와 요구사항을 구조화한다. |
| E | Engineering | 기술 요소, 데이터 처리, 구현 방식을 공학적으로 분석한다. |
| E | Environment | 하드웨어, 소프트웨어, 외부 API, 실행 환경을 정의한다. |
| D | Design | 시스템 구조, 모듈, 데이터 흐름, 테스트 계획을 설계한다. |

대상 시스템은 Waveshare ESP32-C6 보드가 Wi-Fi를 통해 대한민국 기상청 공공데이터 API를 호출하고, 10분 주기로 현재 기온과 오늘 비 가능성을 표시하는 소형 기상 정보 장치이다.

---

# S. Structured: 문제 및 요구사항 구조화

## S-1. 문제 정의

사용자는 별도의 스마트폰 앱이나 웹페이지를 열지 않고도, 책상 위 또는 실내 공간에 놓인 작은 장치를 통해 다음 정보를 즉시 확인하고자 한다.

1. 현재 위치 기준 현재 기온
2. 오늘 비가 올 가능성
3. 강수 가능성이 있다면 대략적인 예보 시각

이를 위해 저전력 마이크로컨트롤러인 ESP32-C6와 공개 기상 데이터를 이용해 간단한 IoT 날씨 표시 장치를 구현한다.

## S-2. 사용자 관점의 목표

| 사용자 요구 | 설명 |
|---|---|
| 현재 온도 확인 | 지정 위치의 현재 기온을 표시한다. |
| 오늘 비 여부 확인 | 오늘 비가 올 가능성이 있는지 직관적으로 표시한다. |
| 자동 갱신 | 사용자가 조작하지 않아도 10분마다 최신 정보를 가져온다. |
| 단순한 설치 | Wi-Fi 정보와 API key만 입력하면 동작한다. |
| 확장 가능성 | Serial 출력에서 LCD 표시로 쉽게 확장할 수 있어야 한다. |

## S-3. 기능 요구사항

| ID | 기능 요구사항 | 현재 구현 상태 |
|---|---|---|
| FR-01 | Wi-Fi에 연결한다. | 구현 |
| FR-02 | NTP를 통해 한국 시간 기준 현재 시각을 얻는다. | 구현 |
| FR-03 | 위도/경도를 기상청 격자 좌표 `nx`, `ny`로 변환한다. | 구현 |
| FR-04 | 기상청 초단기실황 API에서 현재 기온을 가져온다. | 구현 |
| FR-05 | 기상청 단기예보 API에서 오늘의 강수확률과 강수형태를 가져온다. | 구현 |
| FR-06 | `PTY` 또는 `POP`를 기준으로 오늘 비 가능성을 판단한다. | 구현 |
| FR-07 | 10분마다 데이터를 갱신한다. | 구현 |
| FR-08 | 결과를 Serial Monitor에 출력한다. | 구현 |
| FR-09 | LCD에 결과를 표시한다. | 확장 예정 |

## S-4. 비기능 요구사항

| ID | 비기능 요구사항 | 설명 |
|---|---|---|
| NFR-01 | 보안 | Wi-Fi 비밀번호와 API key를 공개 repo에 커밋하지 않는다. |
| NFR-02 | 안정성 | API 호출 실패 시 오류 메시지를 출력한다. |
| NFR-03 | 유지보수성 | 주요 기능을 함수 단위로 분리한다. |
| NFR-04 | 이식성 | Arduino IDE와 ESP32-C6 Dev Module 설정에서 동작하도록 한다. |
| NFR-05 | 확장성 | Serial 출력부를 LCD 출력부로 쉽게 교체할 수 있게 한다. |

## S-5. 개발 범위

현재 개발 범위는 다음과 같다.

- Arduino IDE 기반 ESP32-C6 스케치 작성
- 기상청 API 호출 및 JSON 파싱
- 현재 기온 표시
- 오늘 비 가능성 판단
- 10분 주기 자동 갱신
- GitHub repo 초기 구성
- README 및 SEED 문서 작성

현재 범위에서 제외한 항목은 다음과 같다.

- LCD 모델별 실제 화면 출력 코드
- 터치 UI
- 배터리 최적화
- OTA 업데이트
- 위치 자동 감지
- API key를 별도 secret 파일로 분리하는 구조의 완전 적용

---

# E. Engineering: 공학적 분석

## E-1. 핵심 기술 요소

| 기술 요소 | 역할 |
|---|---|
| ESP32-C6 | Wi-Fi 연결 및 프로그램 실행 |
| Wi-Fi | 기상청 API 호출을 위한 네트워크 연결 |
| HTTPClient | REST API 요청 수행 |
| ArduinoJson | JSON 응답 파싱 |
| NTP time sync | 기상청 API 요청용 기준 시각 계산 |
| KMA grid conversion | 위도/경도를 기상청 격자 좌표로 변환 |
| KMA Ultra Short-term Observation | 현재 기온 수집 |
| KMA Village Forecast | 오늘 강수확률 및 강수형태 수집 |

## E-2. 데이터 소스 분석

본 시스템은 기상청 단기예보 조회서비스의 다음 endpoint를 사용한다.

| Endpoint | 용도 | 사용 데이터 |
|---|---|---|
| `getUltraSrtNcst` | 초단기실황 | `T1H`: 현재 기온 |
| `getVilageFcst` | 단기예보 | `POP`: 강수확률, `PTY`: 강수형태 |

## E-3. 시간 처리 로직

기상청 API는 예보 발표 시각과 실제 데이터 반영 시각이 중요하다. 따라서 다음과 같이 안정성을 고려하였다.

### 현재 기온 요청 시각

`getUltraSrtNcst`는 정시 기준 관측값을 사용한다.

- 현재 분이 45분 이전이면 이전 시간을 기준으로 요청
- 현재 분이 45분 이후이면 현재 정시를 기준으로 요청

예:

| 현재 시각 | 요청 base_time |
|---|---|
| 10:20 | 0900 |
| 10:50 | 1000 |

### 단기예보 요청 시각

`getVilageFcst`의 발표 시각은 02, 05, 08, 11, 14, 17, 20, 23시이다.

API 반영 지연 가능성을 고려해 현재 시각에서 20분을 뺀 뒤, 가장 가까운 이전 발표 시각을 선택한다.

예:

| 현재 시각 | 내부 기준 시각 | 요청 base_time |
|---|---|---|
| 10:10 | 09:50 | 0800 |
| 11:10 | 10:50 | 0800 |
| 11:30 | 11:10 | 1100 |

## E-4. 비 판단 로직

오늘 비 여부는 `PTY`와 `POP` 두 가지를 함께 사용한다.

### `PTY` 기준

`PTY`는 강수형태를 의미한다.

| PTY 값 | 의미 | 본 시스템 판단 |
|---|---|---|
| 0 | 없음 | 비 아님 |
| 1 | 비 | 비 가능성 있음 |
| 2 | 비/눈 | 비 가능성 있음 |
| 3 | 눈 | 비로 보지는 않음 |
| 4 | 소나기 | 비 가능성 있음 |
| 5, 6 | 확장 강수 코드 가능성 | 안전하게 비 가능성 있음으로 처리 |

### `POP` 기준

`POP`는 강수확률이다.

현재 기본 기준은 다음과 같다.

```cpp
const int POP_THRESHOLD = 60;
```

즉, `PTY`에서 비가 명시되지 않았더라도 오늘 최대 `POP`가 60% 이상이면 비 가능성이 있다고 판단한다.

## E-5. 오류 처리 분석

현재 구현은 다음 오류 상황을 고려한다.

| 오류 상황 | 처리 방식 |
|---|---|
| Wi-Fi 연결 실패 | 연결될 때까지 대기 |
| Wi-Fi 연결 끊김 | loop에서 재연결 시도 |
| HTTP 오류 | 오류 코드 출력 |
| JSON 파싱 실패 | 파싱 오류 메시지 출력 |
| 기상청 API resultCode 오류 | resultCode와 resultMsg 출력 |
| `T1H` 데이터 없음 | `T1H not found` 출력 |

## E-6. 보안 고려

공개 GitHub repo에는 다음 정보를 직접 넣지 않는다.

- Wi-Fi SSID/password
- 기상청 API 인증키

현재 코드는 placeholder를 사용한다.

```cpp
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";
const char* KMA_SERVICE_KEY = "YOUR_ENCODED_SERVICE_KEY";
```

추후 개선 시 `secrets.h`를 사용해 실제 인증 정보를 분리하는 것이 바람직하다.

---

# E. Environment: 실행 및 개발 환경

## E-1. 하드웨어 환경

| 항목 | 내용 |
|---|---|
| 보드 | Waveshare ESP32-C6 계열 보드 |
| MCU | ESP32-C6 |
| 네트워크 | Wi-Fi |
| 출력 장치 | 현재 Serial Monitor, 추후 LCD 확장 가능 |
| 전원 | USB 전원 또는 보드 지원 전원 |

## E-2. 소프트웨어 환경

| 항목 | 내용 |
|---|---|
| 개발 도구 | Arduino IDE |
| 보드 설정 | ESP32C6 Dev Module |
| 필수 라이브러리 | ArduinoJson |
| 통신 라이브러리 | WiFi, HTTPClient |
| 시간 동기화 | NTP, KST UTC+9 |
| 저장소 | GitHub `ekyuho/esp32-weather-station` |

## E-3. Arduino IDE 설정

권장 설정은 다음과 같다.

```text
Board: ESP32C6 Dev Module
USB CDC On Boot: Enabled
Upload Speed: 921600 또는 460800
Serial Monitor: 115200 baud
```

## E-4. 외부 서비스 환경

| 외부 서비스 | 역할 |
|---|---|
| data.go.kr | 기상청 API 인증키 발급 |
| apis.data.go.kr | 기상청 API endpoint 제공 |
| NTP server | 현재 시간 동기화 |
| GitHub | 소스 코드 및 문서 관리 |

## E-5. Repository 구조

현재 repository 구조는 다음과 같다.

```text
esp32-weather-station/
├── README.md
├── .gitignore
├── docs/
│   └── SEED.md
└── esp32-weather-station/
    └── esp32-weather-station.ino
```

Arduino IDE에서는 하위 폴더 `esp32-weather-station/esp32-weather-station.ino`를 열어 사용한다.

---

# D. Design: 시스템 설계

## D-1. 전체 구조

```mermaid
flowchart TD
    A[ESP32-C6 Boot] --> B[Wi-Fi 연결]
    B --> C[NTP 시간 동기화]
    C --> D[위도/경도 입력]
    D --> E[KMA 격자 nx, ny 변환]
    E --> F[현재 기온 API 호출]
    E --> G[단기예보 API 호출]
    F --> H[JSON 파싱: T1H]
    G --> I[JSON 파싱: POP, PTY]
    H --> J[WeatherStatus 구성]
    I --> J
    J --> K[Serial Monitor 출력]
    K --> L[10분 대기]
    L --> F
    L --> G
```

## D-2. 주요 모듈 설계

| 모듈 | 주요 함수 | 역할 |
|---|---|---|
| 위치 변환 | `latLonToGrid()` | 위도/경도를 기상청 격자 좌표로 변환 |
| 시간 처리 | `getUltraSrtNcstBase()`, `getVilageFcstBase()` | API 요청용 base_date, base_time 계산 |
| HTTP 통신 | `httpGet()` | REST API GET 요청 수행 |
| URL 생성 | `makeKmaUrl()` | 기상청 API URL 생성 |
| 현재 기온 | `fetchCurrentTemp()` | `T1H` 값을 읽어 현재 기온 반환 |
| 비 예보 | `fetchTodayRain()` | 오늘의 `POP`, `PTY`를 분석 |
| 비 판단 | `isRainLikePTY()` | 강수형태 코드가 비에 해당하는지 판단 |
| 상태 구성 | `updateWeather()` | 현재 기온과 비 예보를 종합 |
| 출력 | `showStatus()` | Serial 또는 LCD에 결과 표시 |

## D-3. 핵심 데이터 구조

### `GridXY`

```cpp
struct GridXY {
  int nx;
  int ny;
};
```

기상청 API 요청에 필요한 격자 좌표를 저장한다.

### `WeatherStatus`

```cpp
struct WeatherStatus {
  bool ok;
  float tempC;
  bool tempValid;
  bool rainCodeFound;
  bool rainLikely;
  int maxPOP;
  String firstRainTime;
  String updated;
  String error;
};
```

한 번의 갱신 주기에서 얻은 날씨 상태 전체를 표현한다.

## D-4. 데이터 흐름 설계

1. 사용자가 코드에 Wi-Fi 정보, 기상청 API key, 위도/경도를 입력한다.
2. ESP32-C6가 Wi-Fi에 연결한다.
3. NTP를 통해 한국 표준시 기준 시간을 얻는다.
4. 위도/경도를 기상청 격자 좌표로 변환한다.
5. 현재 기온 API를 호출한다.
6. 단기예보 API를 호출한다.
7. JSON 응답에서 `T1H`, `POP`, `PTY`를 추출한다.
8. 오늘 비 가능성을 판단한다.
9. 결과를 Serial Monitor에 출력한다.
10. 10분 후 다시 반복한다.

## D-5. 출력 설계

현재 출력은 Serial Monitor 기준이다.

예상 출력 형식:

```text
====================================
Updated: 2026-05-15 10:20:01
Grid nx,ny: 60, 127
Current temperature: 21.3 C
Rain today: unlikely
Max POP today: 20 %
====================================
```

LCD 적용 시에는 `showStatus()` 내부만 교체한다.

예:

```cpp
gfx->fillScreen(BLACK);
gfx->setCursor(10, 20);
gfx->printf("Temp %.1f C", w.tempC);
gfx->setCursor(10, 60);
gfx->printf("Rain: %s", w.rainLikely ? "YES" : "NO");
```

## D-6. 테스트 계획

| 테스트 ID | 테스트 항목 | 확인 내용 |
|---|---|---|
| T-01 | Wi-Fi 연결 | SSID/password 입력 후 IP가 출력되는지 확인 |
| T-02 | NTP 동기화 | 현재 시간이 KST 기준으로 출력되는지 확인 |
| T-03 | 격자 변환 | 지정 위도/경도에서 `nx`, `ny`가 계산되는지 확인 |
| T-04 | 현재 기온 API | `T1H` 값이 정상 출력되는지 확인 |
| T-05 | 단기예보 API | `POP`, `PTY` 값이 정상 파싱되는지 확인 |
| T-06 | 비 판단 | `PTY` 또는 `POP` 기준으로 `rainLikely`가 적절히 설정되는지 확인 |
| T-07 | 10분 갱신 | 10분 주기로 새 데이터가 출력되는지 확인 |
| T-08 | API 오류 | 잘못된 key 입력 시 오류 메시지가 출력되는지 확인 |
| T-09 | Wi-Fi 끊김 | 연결 해제 후 재연결 로직이 동작하는지 확인 |
| T-10 | LCD 확장 | Serial 출력 대신 LCD 출력으로 교체 가능한지 확인 |

## D-7. 향후 개선 설계

| 우선순위 | 개선 항목 | 설명 |
|---|---|---|
| 높음 | `secrets.h` 도입 | Wi-Fi/API key를 코드와 분리 |
| 높음 | LCD 출력 구현 | Waveshare LCD 모델별 화면 표시 적용 |
| 중간 | 지역 설정 UI | 위도/경도를 코드 수정 없이 변경 |
| 중간 | 아이콘 표시 | 맑음, 비, 흐림 등 날씨 아이콘 추가 |
| 중간 | 실패 시 캐시 표시 | API 실패 시 마지막 정상 데이터를 유지 표시 |
| 낮음 | 저전력 모드 | 배터리 사용을 위한 deep sleep 적용 |
| 낮음 | OTA 업데이트 | 무선 펌웨어 업데이트 지원 |
| 낮음 | 웹 설정 페이지 | ESP32 자체 AP 또는 웹 UI로 설정 변경 |

---

# 결론

본 개발 작업은 ESP32-C6를 이용해 공개 기상 데이터를 주기적으로 가져오고, 현재 기온과 오늘 비 가능성을 표시하는 IoT 기상 정보 장치의 최소 기능 제품, 즉 MVP를 구현한 것이다.

SEED 관점에서 보면 다음과 같이 정리할 수 있다.

| 구분 | 핵심 결과 |
|---|---|
| Structured | 현재 기온과 오늘 비 여부를 10분 주기로 확인하는 문제로 구조화 |
| Engineering | 기상청 API, 시간 기준, 격자 변환, JSON 파싱, 비 판단 로직 구현 |
| Environment | Waveshare ESP32-C6, Arduino IDE, Wi-Fi, data.go.kr API 환경 정의 |
| Design | 모듈형 함수 구조, `WeatherStatus` 중심 상태 관리, Serial/LCD 확장 구조 설계 |

현재 repo는 공개 저장소이므로, 실제 Wi-Fi 비밀번호와 기상청 API key는 반드시 로컬에서만 입력해야 한다.
