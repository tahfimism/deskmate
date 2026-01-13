#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

// -------- OLED --------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// -------- PINS --------
#define BTN_UP     2
#define BTN_DOWN   3
#define BTN_SELECT 4
#define BUZZER_PIN 5
#define DHT_PIN    6
#define SONAR_TRIG 7
#define SONAR_ECHO 8

// -------- SENSORS --------
#define DHTTYPE DHT11
DHT dht(DHT_PIN, DHTTYPE);


// parameters ###################



// Pomodoro




// Represents which app is active
enum AppState {
  APP_MENU,
  APP_TEMP,
  APP_POMODORO,
  APP_SONAR,
  APP_BREATHING,
  APP_IDLE
};

AppState currentApp = APP_IDLE;
AppState previousApp = APP_IDLE;






// GLOBAL INPUT STATE (CENTRALIZED)

struct InputState {
  bool up;
  bool down;
  bool select;
  bool selectLong;
};

InputState input;




// Button timing helpers
unsigned long selectPressTime = 0;
const unsigned long LONG_PRESS_TIME = 800; // ms




// SYSTEM TIMING / IDLE TRACKING
unsigned long lastInputTime = 0;
 unsigned long IDLE_TIMEOUT = 5000; // 15 sec → idle animation




// app prototypes ###############

// menu
void menuInit();     // reset selection index
void menuUpdate();   // handle navigation
void menuDraw();     // draw menu list

// temp
void tempInit();     // reset timers
void tempUpdate();   // read DHT (timed)
void tempDraw();     // show temp & humidity

// pomodorro
void pomodoroInit();   // reset timer
void pomodoroUpdate(); // timing logic
void pomodoroDraw();   // show countdown

// breathing
void breathingInit();     // select mode
void breathingUpdate();   // phase + tone
void breathingDraw();     // animation + text


// sonar
void sonarInit();     // reset values
void sonarUpdate();   // read distance
void sonarDraw();     // draw bar / radar


/*
// idle
void idleInit();   // reset animation state
void idleUpdate(); // animate eyes
void idleDraw();   // draw animation

*/



void setup() {
  pinMode(BTN_UP, INPUT_PULLUP);
  pinMode(BTN_DOWN, INPUT_PULLUP);
  pinMode(BTN_SELECT, INPUT_PULLUP);
  pinMode(BUZZER_PIN, OUTPUT);

  dht.begin();

  display.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  display.clearDisplay();
  display.display();

  idleInit(); // start in idle
}



void loop() {
  readInputs();
  handleIdle();

  updateCurrentApp();
  drawCurrentApp();

  display.display(); // ONE display call only
}







// input handling
// GLOBAL state

#define BEEP_FREQ 200     // very low pitch
#define BEEP_TIME 15

// GLOBAL state
bool upPressedPrev = false;
bool downPressedPrev = false;
bool selectPressedPrev = false;

void hapticBeep() {
  tone(BUZZER_PIN, BEEP_FREQ);
  delay(BEEP_TIME);
  noTone(BUZZER_PIN);
}

void readInputs() {
  unsigned long now = millis();

  // --- UP button ---
  bool upNow = !digitalRead(BTN_UP);
  if (upNow && !upPressedPrev) {
    input.up = true;
    upPressedPrev = true;
    lastInputTime = now;
    hapticBeep();
  } else {
    input.up = false;
    if (!upNow) upPressedPrev = false;
  }

  // --- DOWN button ---
  bool downNow = !digitalRead(BTN_DOWN);
  if (downNow && !downPressedPrev) {
    input.down = true;
    downPressedPrev = true;
    lastInputTime = now;
    hapticBeep();
  } else {
    input.down = false;
    if (!downNow) downPressedPrev = false;
  }

  // --- SELECT button ---
  bool selectNow = !digitalRead(BTN_SELECT);

  if (selectNow && !selectPressedPrev) {
    selectPressedPrev = true;
    selectPressTime = now;
    hapticBeep();   // beep only once on press
  }

  if (!selectNow && selectPressedPrev) {
    unsigned long duration = now - selectPressTime;
    input.select = (duration < LONG_PRESS_TIME);
    input.selectLong = (duration >= LONG_PRESS_TIME);
    selectPressedPrev = false;
    selectPressTime = 0;
    lastInputTime = now;
  } else {
    input.select = false;
    input.selectLong = false;
  }
}







// app switching
void switchApp(AppState next) {
  appExit(currentApp);
  previousApp = currentApp;
  currentApp = next;
  appInit(currentApp);
}




void appInit(AppState app) {
  switch (app) {
    case APP_MENU:      menuInit(); break;  
    case APP_TEMP:      tempInit(); break;  
    case APP_POMODORO:  pomodoroInit(); break; 
    case APP_SONAR:     sonarInit(); break;
    case APP_BREATHING: breathingInit(); break;
    case APP_IDLE:      idleInit(); break;
    
  }
}




void updateCurrentApp() {
  switch (currentApp) {
    case APP_MENU:      menuUpdate(); break;  
    case APP_TEMP:      tempUpdate(); break;  
    case APP_POMODORO:  pomodoroUpdate(); break; 
    case APP_SONAR:     sonarUpdate(); break;
    case APP_BREATHING: breathingUpdate(); break;
    case APP_IDLE:      idleUpdate(); break;
     
  }
}



void drawCurrentApp() {
  display.clearDisplay();

  switch (currentApp) {
    case APP_MENU:      menuDraw(); break; 
    case APP_TEMP:      tempDraw(); break;  
    case APP_POMODORO:  pomodoroDraw(); break; 
    case APP_SONAR:     sonarDraw(); break;
    case APP_BREATHING: breathingDraw(); break;
    case APP_IDLE:      idleDraw(); break;
     
  }
}



// app exit
void appExit(AppState app) {
  if (app == APP_BREATHING || app == APP_POMODORO) {
    noTone(BUZZER_PIN); // silence buzzer
  }
}



// idle handling
void handleIdle() { 
  // Only go idle if currently in the menu
  if (currentApp == APP_MENU && (millis() - lastInputTime > IDLE_TIMEOUT)) {
    switchApp(APP_IDLE);
  } 
}








// apps ############################

// ///////////// menu

  const char* menuItems[] = {
    "Temperature",
    "Pomodoro",
    "Sonar",
    "Breathing",
    "Settings"
  };

  const int MENU_COUNT = 6;

  // parameters 
  int menuIndex = 0;       // which item is selected
  int menuTop = 0;         // top visible item
  const int MENU_VISIBLE = 5; // lines visible on screen


  void menuInit() { // reset selection index
    menuIndex = 0;
    menuTop = 0;
  }


  void menuUpdate() {   // handle navigation

    if (input.up) {
      if (menuIndex > 0) {
        menuIndex--;
        
      }
    }

    if (input.down) {
      if (menuIndex < MENU_COUNT - 1) {
        menuIndex++;
      }
    }

    // Scroll logic
    if (menuIndex < menuTop) {
      menuTop = menuIndex;
    }
    if (menuIndex >= menuTop + MENU_VISIBLE) {
      menuTop = menuIndex - MENU_VISIBLE + 1;
    }

    // Open selected app
    if (input.select) {
      switch (menuIndex) {
        case 0: switchApp(APP_TEMP); break;
        case 1: switchApp(APP_POMODORO); break;
        case 2: switchApp(APP_SONAR); break;
        case 3: switchApp(APP_BREATHING); break;
        case 4: /* settings */ break;
      }
    }
  }

  
  void menuDraw() {   // draw menu list
      display.setTextSize(1);
      display.setTextColor(SSD1306_WHITE);

      // Title
      display.setCursor(0, 0);
      display.println("== MENU ==");

      for (int i = 0; i < MENU_VISIBLE; i++) {
        int itemIndex = menuTop + i;
        if (itemIndex >= MENU_COUNT) break;

        int y = 10 + i * 10;

        if (itemIndex == menuIndex) {
          display.fillRect(0, y - 1, 128, 9, SSD1306_WHITE);
          display.setTextColor(SSD1306_BLACK);
        } else {
          display.setTextColor(SSD1306_WHITE);
        }

        display.setCursor(4, y);
        display.println(menuItems[itemIndex]);
      }
    }









// temp app //////////////////////////////////////////

// ---- TEMP APP STATE ----
float temperatureC = 0.0;
float humidity = 0.0;
unsigned long lastDHTRead = 0;
const unsigned long DHT_INTERVAL = 2000; // 2 seconds
bool dhtError = false;

 

void tempInit() {  // reset timers
  lastDHTRead = 0;
  dhtError = false;
}



void tempUpdate() {  // read DHT (timed)
  unsigned long now = millis();

  // Read DHT only every 2 seconds
  if (now - lastDHTRead >= DHT_INTERVAL) {
    lastDHTRead = now;

    float h = dht.readHumidity();
    float t = dht.readTemperature(); // Celsius

    if (isnan(h) || isnan(t)) {
      dhtError = true;
    } else {
      humidity = h;
      temperatureC = t;
      dhtError = false;
    }
  }

  // Exit back to menu on long press
  if (input.selectLong) {
    switchApp(APP_MENU);
  }
}


void tempDraw() {
  display.setTextColor(SSD1306_WHITE);

  if (dhtError) {
    display.setTextSize(2);
    display.setCursor(28, 24);
    display.println("ERROR");
    return;
  }

  // ---- LARGE TEMPERATURE (CENTERED) ----
  display.setTextSize(3);

  int tempInt = (int)temperatureC;
  char tempStr[8];
  sprintf(tempStr, "%d%cC", tempInt, 247);  // °C

  int tempWidth = strlen(tempStr) * 18;     // approx width for size 3
  int tempX = (128 - tempWidth) / 2;

  display.setCursor(tempX, 12);
  display.print(tempStr);

  // ---- HUMIDITY BELOW (SMALL) ----
  display.setTextSize(1);
  display.setCursor(30, 46);
  display.print("Humidity: ");
  display.print((int)humidity);
  display.print("%");
}







// pomodorro ///////////////////////////////////////////////

// -------- POMODORO STATE --------
enum PomodoroPhase {
  POMO_WORK,
  POMO_SHORT_BREAK,
  POMO_LONG_BREAK
};

PomodoroPhase pomoPhase;
unsigned long pomoPhaseStart = 0;
bool pomoRunning = false;
int pomoSessionCount = 0; // completed work sessions

const unsigned long WORK_TIME  = 25UL * 60UL * 1000UL;
const unsigned long SHORT_BREAK_TIME = 5UL * 60UL * 1000UL;
const unsigned long LONG_BREAK_TIME  = 15UL * 60UL * 1000UL;


unsigned long pomodoroStart = 0;
bool pomodoroRunning = false;

unsigned long pomoElapsedBeforePause = 0; // keeps track of elapsed time during pause


 // reset timer
void pomodoroInit() {
  pomoPhase = POMO_WORK;
  pomoPhaseStart = millis();
  pomoRunning = false;
  pomoSessionCount = 0;
  noTone(BUZZER_PIN);
}






 // timing logic
void pomodoroUpdate() {
  unsigned long now = millis();

  // --- Exit to menu with long press ---
  if (input.selectLong) {
    switchApp(APP_MENU);
    return;
  }

  // --- Start / pause toggle with short press ---
  if (input.select) {
    if (pomoRunning) {
      // Pausing: record elapsed time
      pomoElapsedBeforePause = now - pomoPhaseStart;
      pomoRunning = false;
    } else {
      // Resuming: set phase start accounting for elapsed time
      pomoPhaseStart = now - pomoElapsedBeforePause;
      pomoRunning = true;
    }
  }

  // --- Do nothing if paused ---
  if (!pomoRunning) return;

  // --- Determine phase duration ---
  unsigned long phaseDuration;
  if (pomoPhase == POMO_WORK) phaseDuration = WORK_TIME;
  else if (pomoPhase == POMO_SHORT_BREAK) phaseDuration = SHORT_BREAK_TIME;
  else phaseDuration = LONG_BREAK_TIME;

  // --- Check if phase finished ---
  unsigned long elapsed = now - pomoPhaseStart; // always calculate from phaseStart
  if (elapsed >= phaseDuration) {
    tone(BUZZER_PIN, 2000, 300); // phase change beep
    pomoPhaseStart = now;
    pomoElapsedBeforePause = 0;  // reset pause tracker

    // Move to next phase
    if (pomoPhase == POMO_WORK) {
      pomoSessionCount++;
      if (pomoSessionCount % 4 == 0) pomoPhase = POMO_LONG_BREAK;
      else pomoPhase = POMO_SHORT_BREAK;
    } else {
      pomoPhase = POMO_WORK;
    }
  }
}




 // show countdown
void pomodoroDraw() {
  display.setTextColor(SSD1306_WHITE);

  unsigned long now = millis();
  unsigned long phaseDuration;

  if (pomoPhase == POMO_WORK) {
    phaseDuration = WORK_TIME;
  } else if (pomoPhase == POMO_SHORT_BREAK) {
    phaseDuration = SHORT_BREAK_TIME;
  } else {
    phaseDuration = LONG_BREAK_TIME;
  }

  // --- calculate elapsed correctly ---
  unsigned long elapsed;
  if (pomoRunning) {
    elapsed = now - pomoPhaseStart;
  } else {
    elapsed = pomoElapsedBeforePause;  // use paused time
  }

  unsigned long remaining = (elapsed < phaseDuration) ? (phaseDuration - elapsed) : 0;

  int minutes = remaining / 60000;
  int seconds = (remaining % 60000) / 1000;

  // ---- PHASE TITLE ----
  display.setTextSize(1);
  display.setCursor(0, 0);
  if (pomoPhase == POMO_WORK) display.println("WORK");
  else if (pomoPhase == POMO_SHORT_BREAK) display.println("SHORT BREAK");
  else display.println("LONG BREAK");

  // ---- TIMER ----
  display.setTextSize(3);
  char timeStr[6];
  sprintf(timeStr, "%02d:%02d", minutes, seconds);

  int textWidth = 6 * 18;
  int x = (128 - textWidth) / 2;

  display.setCursor(x, 18);
  display.print(timeStr);

  // ---- SESSION COUNT ----
  display.setTextSize(1);
  display.setCursor(0, 54);
  display.print("Sessions: ");
  display.print(pomoSessionCount);

  // ---- STATUS ----
  display.setCursor(90, 54);
  display.print(pomoRunning ? "RUN" : "PAUSE");
}







// breathing 

// -------- BREATHING STATE --------
enum BreathMode {
  BREATH_CALM,
  BREATH_FOCUS,
  BREATH_SLEEP
};

enum BreathPhase {
  PHASE_INHALE,
  PHASE_HOLD,
  PHASE_EXHALE
};

BreathMode breathMode = BREATH_CALM;
BreathPhase breathPhase = PHASE_INHALE;

bool breathingRunning = false;
unsigned long breathPhaseStart = 0;

// durations in seconds
int inhaleTime = 4;
int holdTime   = 2;
int exhaleTime = 4;


// helper 
void loadBreathTimings() {
  if (breathMode == BREATH_CALM) {
    inhaleTime = 4; holdTime = 2; exhaleTime = 4;
  }
  else if (breathMode == BREATH_FOCUS) {
    inhaleTime = 4; holdTime = 0; exhaleTime = 4;
  }
  else { // BREATH_SLEEP
    inhaleTime = 4; holdTime = 6; exhaleTime = 8;
  }
}



 // select mode
void breathingInit() {
  breathMode = BREATH_CALM;
  breathPhase = PHASE_INHALE;
  breathingRunning = false;
  breathPhaseStart = millis();
  loadBreathTimings();
  noTone(BUZZER_PIN);
}





 // phase + tone
void breathingUpdate() {
  unsigned long now = millis();

  // Change mode
  if (input.up) {
    breathMode = (BreathMode)((breathMode + 2) % 3);
    loadBreathTimings();
  }

  if (input.down) {
    breathMode = (BreathMode)((breathMode + 1) % 3);
    loadBreathTimings();
  }

  // Start / pause
  if (input.select) {
    breathingRunning = !breathingRunning;
    breathPhaseStart = now;
  }

  // Exit
  if (input.selectLong) {
    switchApp(APP_MENU);
    return;
  }

  if (!breathingRunning) return;

  int phaseDuration = 0;

  if (breathPhase == PHASE_INHALE) phaseDuration = inhaleTime;
  else if (breathPhase == PHASE_HOLD) phaseDuration = holdTime;
  else phaseDuration = exhaleTime;

  if (phaseDuration == 0) {
    breathPhase = PHASE_EXHALE;
    breathPhaseStart = now;
    return;
  }

  if (now - breathPhaseStart >= (unsigned long)phaseDuration * 1000UL) {
    tone(BUZZER_PIN, 1500, 120);
    breathPhaseStart = now;

    if (breathPhase == PHASE_INHALE) {
      breathPhase = (holdTime > 0) ? PHASE_HOLD : PHASE_EXHALE;
    }
    else if (breathPhase == PHASE_HOLD) {
      breathPhase = PHASE_EXHALE;
    }
    else {
      breathPhase = PHASE_INHALE;
    }
  }
}





 // animation + text
void breathingDraw() {
  display.setTextColor(SSD1306_WHITE);

  // ---- MODE NAME ----
  display.setTextSize(1);
  display.setCursor(0, 0);

  if (breathMode == BREATH_CALM) display.println("CALM  4-2-4");
  else if (breathMode == BREATH_FOCUS) display.println("FOCUS 4-4");
  else display.println("SLEEP 4-6-8");

  // ---- PHASE TEXT ----
  display.setTextSize(2);
  display.setCursor(28, 22);

  if (!breathingRunning) {
    display.println("PAUSED");
    return;
  }

  if (breathPhase == PHASE_INHALE) display.println("INHALE");
  else if (breathPhase == PHASE_HOLD) display.println("HOLD");
  else display.println("EXHALE");

  // ---- COUNTDOWN ----
  unsigned long now = millis();
  int duration = (breathPhase == PHASE_INHALE) ? inhaleTime :
                 (breathPhase == PHASE_HOLD) ? holdTime : exhaleTime;

  int remaining = duration - ((now - breathPhaseStart) / 1000);

  display.setTextSize(3);
  display.setCursor(54, 46);
  display.print(remaining);
}







// sonar ////////////////////////

// -------- SONAR STATE --------
long sonarDistance = -1;                 // -1 = invalid
unsigned long lastSonarRead = 0;
const unsigned long SONAR_INTERVAL = 120; // ms

// -------- INIT --------
void sonarInit() {
  pinMode(SONAR_TRIG, OUTPUT);
  pinMode(SONAR_ECHO, INPUT);
  digitalWrite(SONAR_TRIG, LOW);
  sonarDistance = -1;
  lastSonarRead = 0;
}

// -------- UPDATE --------
void sonarUpdate() {
  unsigned long now = millis();

  // Read distance every SONAR_INTERVAL
  if (now - lastSonarRead >= SONAR_INTERVAL) {
    lastSonarRead = now;

    // Trigger a clean 10µs pulse
    digitalWrite(SONAR_TRIG, LOW);
    delayMicroseconds(5);              // small LOW delay
    digitalWrite(SONAR_TRIG, HIGH);
    delayMicroseconds(10);             // 10µs HIGH pulse
    digitalWrite(SONAR_TRIG, LOW);

    // Read echo
    long duration = pulseIn(SONAR_ECHO, HIGH, 30000); // 30ms timeout (~5m)
    if (duration > 0) {
      sonarDistance = duration / 58;   // cm
    } else {
      sonarDistance = -1;              // invalid reading
    }
  }

  // Exit to menu on long press
  if (input.selectLong) {
    switchApp(APP_MENU);
  }
}

// -------- DRAW --------
void sonarDraw() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // ---- TITLE ----
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("SONAR");

  // ---- DISTANCE TEXT ----
  display.setTextSize(2);
  display.setCursor(16, 16);

  if (sonarDistance <= 0 || sonarDistance > 400) {
    display.println("-- cm");
  } else {
    display.print(sonarDistance);
    display.println(" cm");
  }

  // ---- BAR GRAPH ----
  int barMaxWidth = 120;
  int barX = 4;
  int barY = 46;

  int mapped = sonarDistance;
  if (mapped < 0) mapped = 0;
  if (mapped > 200) mapped = 200;

  int barWidth = map(mapped, 0, 200, barMaxWidth, 0); // closer = bigger bar

  display.drawRect(barX, barY, barMaxWidth, 10, SSD1306_WHITE);
  display.fillRect(barX, barY, barWidth, 10, SSD1306_WHITE);
}





/*
// idle
void idleInit();   // reset animation state
void idleUpdate(); // animate eyes
void idleDraw();   // draw animation



*/



// -------- IDLE STATE --------
unsigned long idleLastBlink = 0;
bool eyesOpen = true;
const unsigned long BLINK_INTERVAL = 1500; // ms

void idleInit() {
  idleLastBlink = millis();
  eyesOpen = true;
}

void idleUpdate() {
  unsigned long now = millis();

  // Toggle eyes every interval
  if (now - idleLastBlink >= BLINK_INTERVAL) {
    eyesOpen = !eyesOpen;
    idleLastBlink = now;
  }

  // Exit to menu on button press
  if (input.select || input.selectLong) {
    switchApp(APP_MENU);
  }
}

void idleDraw() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // ---- CAT EARS ----
  // Smaller and slightly higher
  // Left ear
  display.drawLine(32, 22, 38, 16, SSD1306_WHITE);
  display.drawLine(38, 16, 44, 22, SSD1306_WHITE);
  // Right ear
  display.drawLine(84, 22, 90, 16, SSD1306_WHITE);
  display.drawLine(90, 16, 96, 22, SSD1306_WHITE);

  // ---- CAT EYES ----
  int eyeY = 32;
  int eyeLeftX = 50;   // moved a bit left
  int eyeRightX = 78;  // moved a bit right, more distant

  if (eyesOpen) {
    display.fillCircle(eyeLeftX, eyeY, 4, SSD1306_WHITE);  // larger white eye
    display.fillCircle(eyeRightX, eyeY, 4, SSD1306_WHITE); // larger white eye
    display.fillCircle(eyeLeftX, eyeY, 1, SSD1306_BLACK);  // pupil
    display.fillCircle(eyeRightX, eyeY, 1, SSD1306_BLACK); // pupil
  } else {
    // closed eyes
    display.drawLine(eyeLeftX - 4, eyeY, eyeLeftX + 4, eyeY, SSD1306_WHITE);
    display.drawLine(eyeRightX - 4, eyeY, eyeRightX + 4, eyeY, SSD1306_WHITE);
  }

  // ---- CAT MOUTH ----
  display.drawLine(60, 42, 68, 42, SSD1306_WHITE);

  // ---- Removed ZZZ ----
}






// Settings

unsigned long idleTimeoutOptions[] = {3000, 5000, 10000, 15000}; // ms
int idleTimeoutIndex = 1; // default 5000ms
const int IDLE_TIMEOUT_OPTIONS_COUNT = 4;


void settingsInit() {
  // nothing to reset for now
}

void settingsUpdate() {
  // UP/DOWN to change option
  if (input.up) {
    idleTimeoutIndex--;
    if (idleTimeoutIndex < 0) idleTimeoutIndex = IDLE_TIMEOUT_OPTIONS_COUNT - 1;
  }
  if (input.down) {
    idleTimeoutIndex++;
    if (idleTimeoutIndex >= IDLE_TIMEOUT_OPTIONS_COUNT) idleTimeoutIndex = 0;
  }

  // SELECT to apply current option and go back to menu
  if (input.select) {
    IDLE_TIMEOUT = idleTimeoutOptions[idleTimeoutIndex];  // apply new timeout
    switchApp(APP_MENU);
  }
}

void settingsDraw() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("Settings");

  display.setCursor(0, 16);
  display.println("Idle Timeout:");

  display.setTextSize(2);
  display.setCursor(10, 30);
  display.print(idleTimeoutOptions[idleTimeoutIndex] / 1000); // show in seconds
  display.println("s");
}





