/**
 * @file deskmate.ino
 * @brief DeskMate - Arduino-based Multifunctional Desk Assistant
 * 
 * DeskMate is a standalone, Arduino-based productivity and wellness device that
 * integrates multiple utilities into a single compact system. It operates without
 * computer or smartphone dependency, using physical buttons and an OLED display.
 * 
 * Features:
 * - Pomodoro Timer: 25/5/15 min work/break cycles with session tracking
 * - Temperature & Humidity Monitor: Real-time environmental readings via DHT11
 * - Ultrasonic Distance Sensor: Object proximity detection up to 200cm
 * - Guided Breathing Exercises: Calm, Focus, and Sleep breathing patterns
 * - Idle Screensaver: Animated cat face with blinking eyes
 * 
 * Hardware Requirements:
 * - Arduino Uno/Nano or compatible
 * - SSD1306 128x64 OLED Display (I2C)
 * - DHT11 Temperature & Humidity Sensor
 * - HC-SR04 Ultrasonic Distance Sensor
 * - 3x Tactile Push Buttons (UP, DOWN, SELECT)
 * - Passive Buzzer for audio feedback
 * 
 * @author Tahfim
 * @version 1.0.0
 * @date 2025
 */

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

/* ===========================================================================
 * HARDWARE CONFIGURATION
 * ===========================================================================
 * Pin assignments and display configuration for the DeskMate hardware.
 * Modify these values to match your specific wiring setup.
 * ===========================================================================
 */

// -------- OLED Display Configuration --------
#define SCREEN_WIDTH 128   ///< OLED display width in pixels
#define SCREEN_HEIGHT 64   ///< OLED display height in pixels
#define OLED_RESET -1      ///< Reset pin (-1 if sharing Arduino reset)

/**
 * @brief OLED display driver instance
 * Uses I2C communication at address 0x3C (set in setup())
 */
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// -------- Pin Definitions --------
#define BTN_UP     2   ///< Pin for UP navigation button (with internal pullup)
#define BTN_DOWN   3   ///< Pin for DOWN navigation button (with internal pullup)
#define BTN_SELECT 4   ///< Pin for SELECT/confirm button (with internal pullup)
#define BUZZER_PIN 5   ///< Pin for passive buzzer (PWM capable)
#define DHT_PIN    6   ///< Pin for DHT11 data line
#define SONAR_TRIG 7   ///< Pin for HC-SR04 trigger signal
#define SONAR_ECHO 8   ///< Pin for HC-SR04 echo signal

// -------- Sensor Configuration --------
#define DHTTYPE DHT11  ///< DHT sensor type (DHT11 or DHT22)

/**
 * @brief DHT temperature and humidity sensor instance
 */
DHT dht(DHT_PIN, DHTTYPE);


/* ===========================================================================
 * APPLICATION STATE MACHINE
 * ===========================================================================
 * The system uses a finite state machine to manage transitions between
 * different application screens. Each app has init(), update(), and draw()
 * functions following a consistent lifecycle pattern.
 * ===========================================================================
 */

/**
 * @enum AppState
 * @brief Application states representing each screen/mode of the device
 * 
 * The device operates as a state machine with one active app at a time.
 * Transitions are handled via switchApp() to ensure proper cleanup and init.
 */
enum AppState {
  APP_MENU,      ///< Main menu - navigation hub for all features
  APP_TEMP,      ///< Temperature & humidity display screen
  APP_POMODORO,  ///< Pomodoro timer with work/break cycles
  APP_SONAR,     ///< Ultrasonic distance measurement screen
  APP_BREATHING, ///< Guided breathing exercise screen
  APP_IDLE       ///< Idle screensaver (animated cat)
};

AppState currentApp = APP_IDLE;   ///< Currently active application state
AppState previousApp = APP_IDLE;  ///< Previous app (for potential back navigation)


/* ===========================================================================
 * INPUT HANDLING SYSTEM
 * ===========================================================================
 * Centralized button input state with edge detection and long-press support.
 * Uses active-low configuration with internal pullup resistors.
 * ===========================================================================
 */

/**
 * @struct InputState
 * @brief Stores the processed state of all input buttons for the current frame
 * 
 * This struct provides a clean interface for apps to check button states.
 * Values are true only on the frame the event occurs (edge-triggered).
 * 
 * @note All buttons use active-low logic with internal pullups
 */
struct InputState {
  bool up;         ///< True on UP button press edge (single frame)
  bool down;       ///< True on DOWN button press edge (single frame)
  bool select;     ///< True on SELECT short press release (<800ms)
  bool selectLong; ///< True on SELECT long press release (>=800ms)
};

InputState input;  ///< Global input state updated each loop cycle

// -------- Button Timing Configuration --------
unsigned long selectPressTime = 0;         ///< Timestamp when SELECT was pressed
const unsigned long LONG_PRESS_TIME = 800; ///< Threshold for long press (ms)


/* ===========================================================================
 * IDLE TIMEOUT SYSTEM
 * ===========================================================================
 * Automatic idle screensaver activation to prevent OLED burn-in and
 * provide visual feedback when device is not in active use.
 * ===========================================================================
 */

unsigned long lastInputTime = 0;       ///< Timestamp of most recent button press
unsigned long IDLE_TIMEOUT = 5000;     ///< Time until idle activation (ms, configurable)


/* ===========================================================================
 * FUNCTION PROTOTYPES
 * ===========================================================================
 * Forward declarations for all application lifecycle functions.
 * Each app follows the init/update/draw pattern for consistency.
 * ===========================================================================
 */

// Menu Application
void menuInit();     ///< Reset menu selection to first item
void menuUpdate();   ///< Handle UP/DOWN navigation and SELECT
void menuDraw();     ///< Render scrollable menu list

// Temperature Application
void tempInit();     ///< Reset DHT read timer
void tempUpdate();   ///< Read sensor data at intervals
void tempDraw();     ///< Display temperature and humidity

// Pomodoro Application
void pomodoroInit();   ///< Reset timer and session count
void pomodoroUpdate(); ///< Handle timing, pausing, phase transitions
void pomodoroDraw();   ///< Render countdown and status

// Breathing Application
void breathingInit();   ///< Reset to default breathing mode
void breathingUpdate(); ///< Manage phases and audio cues
void breathingDraw();   ///< Display phase and countdown

// Sonar Application
void sonarInit();     ///< Configure ultrasonic sensor pins
void sonarUpdate();   ///< Read distance at intervals
void sonarDraw();     ///< Display distance and bar graph


/* ===========================================================================
 * CORE SYSTEM FUNCTIONS
 * ===========================================================================
 */

/**
 * @brief Arduino setup function - initializes all hardware and starts idle mode
 * 
 * Performs the following initialization sequence:
 * 1. Configures button pins with internal pullup resistors
 * 2. Sets buzzer pin as output
 * 3. Initializes DHT sensor
 * 4. Initializes OLED display via I2C
 * 5. Enters idle screensaver mode
 * 
 * @note Called once at power-on or reset
 * @note Display uses I2C address 0x3C (common for SSD1306)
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


/**
 * @brief Arduino main loop - executes the application cycle
 * 
 * Runs continuously after setup, performing:
 * 1. Read and process all button inputs
 * 2. Check for idle timeout condition
 * 3. Update current application logic
 * 4. Clear and redraw display buffer
 * 5. Push buffer to physical display
 * 
 * @note Display is updated exactly once per loop via display.display()
 *       This single-call pattern prevents flickering and tearing
 */
void loop() {
  readInputs();
  handleIdle();

  updateCurrentApp();
  drawCurrentApp();

  display.display(); // ONE display call only
}


/* ===========================================================================
 * INPUT PROCESSING
 * ===========================================================================
 */

// -------- Haptic Feedback Configuration --------
#define BEEP_FREQ 200  ///< Button press beep frequency (Hz) - low pitch
#define BEEP_TIME 15   ///< Button press beep duration (ms)

// -------- Button State Tracking --------
bool upPressedPrev = false;     ///< Previous frame UP button state
bool downPressedPrev = false;   ///< Previous frame DOWN button state
bool selectPressedPrev = false; ///< Previous frame SELECT button state

/**
 * @brief Produces a short low-frequency beep for tactile feedback
 * 
 * Creates an audible click when buttons are pressed, improving
 * the user experience by confirming input registration.
 * 
 * @note Uses blocking delay() - acceptable for very short duration
 * @note Frequency is intentionally low (200Hz) for subtle feedback
 */
void hapticBeep() {
  tone(BUZZER_PIN, BEEP_FREQ);
  delay(BEEP_TIME);
  noTone(BUZZER_PIN);
}

/**
 * @brief Reads all button inputs and updates the global InputState
 * 
 * Implements edge detection for UP and DOWN buttons, plus short/long
 * press differentiation for SELECT. Updates lastInputTime for idle tracking.
 * 
 * Implementation details:
 * - Buttons use active-low logic (pressed = LOW due to pullup)
 * - UP/DOWN trigger on press edge (falling edge of signal)
 * - SELECT differentiates short (<800ms) vs long (>=800ms) on release
 * - Haptic beep fires once per press event
 * 
 * @note Called once per loop() iteration
 * @note All input flags are single-frame (reset each call)
 * 
 * @sideeffect Updates global `input` struct
 * @sideeffect Updates `lastInputTime` on any button press
 * @sideeffect Calls hapticBeep() on button press
 */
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


/* ===========================================================================
 * APPLICATION LIFECYCLE MANAGEMENT
 * ===========================================================================
 */

/**
 * @brief Transitions from current app to a new app with proper lifecycle
 * 
 * Handles the complete transition between application states:
 * 1. Calls exit handler for current app (cleanup)
 * 2. Stores current as previous (for potential back navigation)
 * 3. Sets new current app
 * 4. Calls init handler for new app
 * 
 * @param next The AppState to transition to
 * 
 * @note Always use this function for state changes to ensure cleanup
 * @sideeffect Modifies currentApp and previousApp globals
 * @sideeffect Calls appExit() and appInit()
 */
void switchApp(AppState next) {
  appExit(currentApp);
  previousApp = currentApp;
  currentApp = next;
  appInit(currentApp);
}


/**
 * @brief Routes to the appropriate init function for the given app
 * 
 * Dispatches initialization based on app type. Each app's init function
 * resets its internal state to default values.
 * 
 * @param app The AppState to initialize
 * 
 * @note Called by switchApp() during state transitions
 */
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


/**
 * @brief Routes to the appropriate update function for the current app
 * 
 * Dispatches per-frame logic update based on current app state.
 * Each app's update function handles input processing and state changes.
 * 
 * @note Called once per loop() iteration
 */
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


/**
 * @brief Routes to the appropriate draw function for the current app
 * 
 * Clears the display buffer then dispatches rendering based on current
 * app state. Each app's draw function renders its UI to the buffer.
 * 
 * @note Buffer is pushed to display in loop() after this call
 * @note Clears display at start to prevent artifacts
 */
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


/**
 * @brief Performs cleanup when exiting an application
 * 
 * Handles any necessary cleanup before leaving an app, currently:
 * - Silences buzzer for apps that use audio (Breathing, Pomodoro)
 * 
 * @param app The AppState being exited
 * 
 * @note Called by switchApp() before transition
 */
void appExit(AppState app) {
  if (app == APP_BREATHING || app == APP_POMODORO) {
    noTone(BUZZER_PIN); // silence buzzer
  }
}


/**
 * @brief Checks for idle timeout and activates screensaver if needed
 * 
 * Monitors time since last user input. When idle timeout is exceeded
 * and user is in the menu, transitions to idle screensaver.
 * 
 * Design rationale:
 * - Only triggers from menu (not mid-activity like Pomodoro)
 * - Prevents OLED burn-in from static menu display
 * - Provides visual feedback that device is still powered
 * 
 * @note Called once per loop() iteration
 * @sideeffect May call switchApp(APP_IDLE)
 */
void handleIdle() { 
  // Only go idle if currently in the menu
  if (currentApp == APP_MENU && (millis() - lastInputTime > IDLE_TIMEOUT)) {
    switchApp(APP_IDLE);
  } 
}


/* ===========================================================================
 * MENU APPLICATION
 * ===========================================================================
 * Main navigation hub providing access to all device features.
 * Implements a scrolling list with highlight selection.
 * ===========================================================================
 */

/// @brief Array of menu item labels displayed to user
const char* menuItems[] = {
  "Temperature",
  "Pomodoro",
  "Sonar",
  "Breathing",
  "Settings"
};

const int MENU_COUNT = 6;       ///< Total number of menu items (including hidden)
int menuIndex = 0;              ///< Currently highlighted menu item index
int menuTop = 0;                ///< Index of top visible item (for scrolling)
const int MENU_VISIBLE = 5;     ///< Number of items visible at once on screen

/**
 * @brief Initializes the menu application state
 * 
 * Resets menu selection to first item and scroll position to top.
 * Called when entering menu from another app.
 */
void menuInit() {
  menuIndex = 0;
  menuTop = 0;
}


/**
 * @brief Handles menu navigation and selection input
 * 
 * Input handling:
 * - UP: Move selection up (with bounds checking)
 * - DOWN: Move selection down (with bounds checking)
 * - SELECT: Open the selected application
 * 
 * Implements auto-scroll to keep selection visible within the
 * MENU_VISIBLE window.
 * 
 * @sideeffect Modifies menuIndex, menuTop
 * @sideeffect May call switchApp() on selection
 */
void menuUpdate() {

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

  
/**
 * @brief Renders the menu list with current selection highlighted
 * 
 * Draws a scrollable list of menu items with:
 * - Title header "== MENU =="
 * - Visible items based on scroll position
 * - Inverted colors (white bg, black text) for selected item
 * 
 * @note Uses text size 1 for maximum items on screen
 */
void menuDraw() {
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


/* ===========================================================================
 * TEMPERATURE APPLICATION
 * ===========================================================================
 * Displays real-time temperature and humidity readings from DHT11 sensor.
 * Updates readings every 2 seconds to comply with sensor limitations.
 * ===========================================================================
 */

// -------- Temperature App State --------
float temperatureC = 0.0;        ///< Current temperature reading in Celsius
float humidity = 0.0;            ///< Current relative humidity percentage
unsigned long lastDHTRead = 0;   ///< Timestamp of last sensor read
const unsigned long DHT_INTERVAL = 2000; ///< Minimum interval between reads (ms)
bool dhtError = false;           ///< True if last read failed

 
/**
 * @brief Initializes the temperature display application
 * 
 * Resets the read timer and error flag to force immediate
 * sensor reading on first update.
 */
void tempInit() {
  lastDHTRead = 0;
  dhtError = false;
}


/**
 * @brief Updates temperature readings at safe intervals
 * 
 * Reads DHT11 sensor every DHT_INTERVAL milliseconds (2s).
 * Handles sensor errors gracefully by setting error flag.
 * Long press on SELECT returns to menu.
 * 
 * Design rationale:
 * - DHT11 requires minimum 1s between reads for accuracy
 * - 2s interval provides margin and reduces power consumption
 * - Non-blocking design maintains UI responsiveness
 * 
 * @sideeffect Updates temperatureC, humidity, dhtError globals
 * @sideeffect May call switchApp(APP_MENU) on long press
 */
void tempUpdate() {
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


/**
 * @brief Renders temperature and humidity display
 * 
 * Layout:
 * - Large centered temperature (size 3) with degree symbol
 * - Smaller humidity reading below (size 1)
 * - Error message if sensor read failed
 * 
 * @note Uses ASCII 247 for degree symbol (°)
 */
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


/* ===========================================================================
 * POMODORO TIMER APPLICATION
 * ===========================================================================
 * Implements the Pomodoro Technique with configurable work/break cycles.
 * Standard timing: 25min work, 5min short break, 15min long break (every 4th).
 * ===========================================================================
 */

/**
 * @enum PomodoroPhase
 * @brief Represents the current phase of the Pomodoro cycle
 */
enum PomodoroPhase {
  POMO_WORK,        ///< Active work session (25 minutes)
  POMO_SHORT_BREAK, ///< Short rest period (5 minutes)
  POMO_LONG_BREAK   ///< Extended rest after 4 work sessions (15 minutes)
};

// -------- Pomodoro State --------
PomodoroPhase pomoPhase;           ///< Current timer phase
unsigned long pomoPhaseStart = 0;  ///< Timestamp when current phase started
bool pomoRunning = false;          ///< Timer running/paused state
int pomoSessionCount = 0;          ///< Completed work sessions count

// -------- Timing Constants --------
const unsigned long WORK_TIME  = 25UL * 60UL * 1000UL;        ///< Work duration: 25 minutes
const unsigned long SHORT_BREAK_TIME = 5UL * 60UL * 1000UL;   ///< Short break: 5 minutes
const unsigned long LONG_BREAK_TIME  = 15UL * 60UL * 1000UL;  ///< Long break: 15 minutes

unsigned long pomodoroStart = 0;          ///< Legacy timestamp (unused)
bool pomodoroRunning = false;             ///< Legacy flag (unused)
unsigned long pomoElapsedBeforePause = 0; ///< Elapsed time stored during pause


/**
 * @brief Initializes the Pomodoro timer application
 * 
 * Resets timer to beginning of first work phase with:
 * - Phase set to WORK
 * - Timer stopped (paused)
 * - Session count zeroed
 * - Buzzer silenced
 */
void pomodoroInit() {
  pomoPhase = POMO_WORK;
  pomoPhaseStart = millis();
  pomoRunning = false;
  pomoSessionCount = 0;
  noTone(BUZZER_PIN);
}


/**
 * @brief Updates Pomodoro timer logic each frame
 * 
 * Handles:
 * - Long press: Exit to menu
 * - Short press: Toggle pause/resume
 * - Phase completion: Transition to next phase with beep
 * - Session tracking: Increment count, trigger long break every 4th
 * 
 * Pause implementation:
 * - Stores elapsed time when pausing
 * - Restores from elapsed time when resuming
 * - Prevents timer drift during pauses
 * 
 * @sideeffect Updates pomoPhase, pomoRunning, pomoSessionCount
 * @sideeffect Triggers buzzer on phase transitions
 */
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


/**
 * @brief Renders the Pomodoro timer display
 * 
 * Layout:
 * - Phase name at top (WORK / SHORT BREAK / LONG BREAK)
 * - Large centered countdown timer (MM:SS format, size 3)
 * - Session count at bottom left
 * - Running status at bottom right (RUN/PAUSE)
 * 
 * @note Correctly displays paused time without counting
 */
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


/* ===========================================================================
 * BREATHING EXERCISE APPLICATION
 * ===========================================================================
 * Guided breathing exercises with three preset patterns for different goals.
 * Uses audio cues to signal phase transitions.
 * ===========================================================================
 */

/**
 * @enum BreathMode
 * @brief Breathing exercise patterns with different timing ratios
 */
enum BreathMode {
  BREATH_CALM,  ///< Balanced 4-2-4 pattern for general relaxation
  BREATH_FOCUS, ///< Quick 4-4 pattern (no hold) for alertness
  BREATH_SLEEP  ///< Extended 4-6-8 pattern for sleep preparation
};

/**
 * @enum BreathPhase
 * @brief Current phase within a breathing cycle
 */
enum BreathPhase {
  PHASE_INHALE, ///< Breathing in phase
  PHASE_HOLD,   ///< Holding breath phase (may be 0 duration)
  PHASE_EXHALE  ///< Breathing out phase
};

// -------- Breathing State --------
BreathMode breathMode = BREATH_CALM;     ///< Currently selected breathing pattern
BreathPhase breathPhase = PHASE_INHALE;  ///< Current phase in cycle
bool breathingRunning = false;           ///< Exercise running/paused state
unsigned long breathPhaseStart = 0;      ///< Timestamp of current phase start

// -------- Phase Durations (seconds) --------
int inhaleTime = 4;  ///< Duration of inhale phase
int holdTime   = 2;  ///< Duration of hold phase (0 to skip)
int exhaleTime = 4;  ///< Duration of exhale phase


/**
 * @brief Loads timing values based on selected breathing mode
 * 
 * Sets inhaleTime, holdTime, exhaleTime based on breathMode:
 * - CALM:  4-2-4 (balanced relaxation)
 * - FOCUS: 4-0-4 (no hold, maintains alertness)
 * - SLEEP: 4-6-8 (extended exhale promotes sleep)
 * 
 * @sideeffect Updates inhaleTime, holdTime, exhaleTime globals
 */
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


/**
 * @brief Initializes the breathing exercise application
 * 
 * Resets to:
 * - CALM mode selected
 * - INHALE phase ready
 * - Exercise paused
 * - Timings loaded
 * - Buzzer silenced
 */
void breathingInit() {
  breathMode = BREATH_CALM;
  breathPhase = PHASE_INHALE;
  breathingRunning = false;
  breathPhaseStart = millis();
  loadBreathTimings();
  noTone(BUZZER_PIN);
}


/**
 * @brief Updates breathing exercise state each frame
 * 
 * Input handling:
 * - UP/DOWN: Cycle through breathing modes
 * - SELECT: Toggle start/pause
 * - LONG SELECT: Exit to menu
 * 
 * Phase transitions:
 * - Automatically advances through INHALE -> HOLD -> EXHALE -> INHALE
 * - Skips HOLD phase if holdTime is 0 (FOCUS mode)
 * - Plays beep on each phase transition
 * 
 * @sideeffect Updates breathPhase, breathingRunning, breathMode
 * @sideeffect Triggers buzzer on phase transitions
 */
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


/**
 * @brief Renders the breathing exercise display
 * 
 * Layout:
 * - Mode name with timing pattern at top (e.g., "CALM 4-2-4")
 * - Large phase instruction (INHALE / HOLD / EXHALE) or PAUSED
 * - Large countdown number for current phase
 * 
 * @note Countdown shows seconds remaining in current phase
 */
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


/* ===========================================================================
 * SONAR DISTANCE SENSOR APPLICATION
 * ===========================================================================
 * Displays real-time distance measurements from HC-SR04 ultrasonic sensor.
 * Includes visual bar graph representation of proximity.
 * ===========================================================================
 */

// -------- Sonar State --------
long sonarDistance = -1;                 ///< Last distance reading in cm (-1 = invalid)
unsigned long lastSonarRead = 0;         ///< Timestamp of last sensor read
const unsigned long SONAR_INTERVAL = 120; ///< Minimum interval between reads (ms)

/**
 * @brief Initializes the sonar distance sensor application
 * 
 * Configures HC-SR04 pins and resets reading state:
 * - TRIG pin as OUTPUT for ultrasonic pulse
 * - ECHO pin as INPUT for return signal
 * - Distance reset to invalid (-1)
 */
void sonarInit() {
  pinMode(SONAR_TRIG, OUTPUT);
  pinMode(SONAR_ECHO, INPUT);
  digitalWrite(SONAR_TRIG, LOW);
  sonarDistance = -1;
  lastSonarRead = 0;
}

/**
 * @brief Reads ultrasonic distance at regular intervals
 * 
 * HC-SR04 operation:
 * 1. Send 10µs HIGH pulse on TRIG pin
 * 2. Measure duration of HIGH signal on ECHO pin
 * 3. Calculate distance: duration / 58 = centimeters
 * 
 * Design notes:
 * - 120ms interval prevents echo interference
 * - 30ms timeout limits max range to ~5m
 * - Invalid readings marked as -1
 * 
 * @sideeffect Updates sonarDistance global
 * @sideeffect May call switchApp(APP_MENU) on long press
 */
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

/**
 * @brief Renders sonar distance display with bar graph
 * 
 * Layout:
 * - "SONAR" title at top
 * - Large distance value (size 2) with "cm" unit
 * - Horizontal bar graph showing proximity (closer = longer bar)
 * 
 * Bar graph:
 * - Maps 0-200cm range to full bar width
 * - Inverted: closer objects show longer bars
 * - Invalid readings show "-- cm"
 */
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


/* ===========================================================================
 * IDLE SCREENSAVER APPLICATION
 * ===========================================================================
 * Animated cat face screensaver to prevent OLED burn-in and provide
 * visual feedback when device is not in active use.
 * ===========================================================================
 */

// -------- Idle State --------
unsigned long idleLastBlink = 0;            ///< Timestamp of last eye state change
bool eyesOpen = true;                       ///< Current eye state (open/closed)
const unsigned long BLINK_INTERVAL = 1500;  ///< Time between blinks (ms)

/**
 * @brief Initializes the idle screensaver
 * 
 * Resets animation state with eyes open and timer started.
 */
void idleInit() {
  idleLastBlink = millis();
  eyesOpen = true;
}

/**
 * @brief Updates idle animation state
 * 
 * Toggles eye state at regular intervals to create blinking effect.
 * Any button press (SELECT or LONG SELECT) returns to menu.
 * 
 * @sideeffect Toggles eyesOpen global
 * @sideeffect May call switchApp(APP_MENU) on input
 */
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

/**
 * @brief Renders the idle cat face animation
 * 
 * Draws a simple cat face with:
 * - Two triangular ears at top
 * - Two circular eyes with pupils (when open)
 * - Horizontal line eyes (when closed/blinking)
 * - Small horizontal mouth line
 * 
 * Design rationale:
 * - Simple geometry minimizes draw time
 * - Alternating eye states prevent OLED burn-in
 * - Cute character provides personality to device
 */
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
}


/* ===========================================================================
 * SETTINGS APPLICATION
 * ===========================================================================
 * Configuration screen for adjusting device parameters.
 * Currently supports idle timeout adjustment.
 * ===========================================================================
 */

/// @brief Available idle timeout options in milliseconds
unsigned long idleTimeoutOptions[] = {3000, 5000, 10000, 15000};
int idleTimeoutIndex = 1;              ///< Current selection index (default 5000ms)
const int IDLE_TIMEOUT_OPTIONS_COUNT = 4; ///< Number of timeout options

/**
 * @brief Initializes the settings application
 * 
 * Currently no state to reset - selection persists between visits.
 */
void settingsInit() {
  // nothing to reset for now
}

/**
 * @brief Updates settings selection based on input
 * 
 * Input handling:
 * - UP: Previous option (wraps around)
 * - DOWN: Next option (wraps around)
 * - SELECT: Apply selected timeout and return to menu
 * 
 * @sideeffect Modifies idleTimeoutIndex
 * @sideeffect Updates IDLE_TIMEOUT global on confirm
 * @sideeffect Calls switchApp(APP_MENU) on confirm
 */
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

/**
 * @brief Renders the settings screen
 * 
 * Layout:
 * - "Settings" title at top
 * - "Idle Timeout:" label
 * - Large current value in seconds (size 2)
 */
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
