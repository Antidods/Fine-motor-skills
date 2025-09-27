#include <Arduino.h>
#include <LiquidCrystal.h>
#include <stdio.h>

enum class Button : uint8_t {
  None,
  Right,
  Up,
  Down,
  Left,
  Select
};

LiquidCrystal lcd(8, 9, 4, 5, 6, 7);

const uint8_t BUTTON_PIN = A0;
const uint32_t AUTO_SWITCH_MS = 25000;
const uint32_t REWARD_DURATION_MS = 5000;
const uint16_t MIN_FRAME_DELAY = 120;
const uint16_t MAX_FRAME_DELAY = 600;
const uint16_t SPEED_STEP = 40;
const uint32_t INPUT_DEBOUNCE_MS = 1000;

uint16_t frameDelayMs = 320;
bool autoScene = true;
bool sceneNeedsReset = true;
uint8_t sceneIndex = 0;
uint32_t lastSceneSwitch = 0;

bool rewardActive = false;
uint32_t rewardUntil = 0;
bool displayBlank = true;

bool menuVisible = false;
uint8_t upPressCount = 0;
uint32_t firstUpTime = 0;
const uint32_t UP_COMBO_WINDOW = 3000;

bool selectHoldActive = false;
bool selectHoldUsed = false;
uint32_t selectHoldStart = 0;
const uint32_t MENU_CLOSE_HOLD_MS = 1500;

const uint8_t TRIGGER_PINS[] = {
    22, 23, 24, 25, 26, 27, 28, 29,
    30, 31, 32, 33, 34, 35, 36, 37,
    38, 39, 40, 41, 42, 43, 44, 45,
    46, 47, 48, 49, 50, 51, 52, 53};
const uint8_t TRIGGER_COUNT = sizeof(TRIGGER_PINS) / sizeof(TRIGGER_PINS[0]);
uint8_t triggerStates[TRIGGER_COUNT];
uint8_t triggerRawStates[TRIGGER_COUNT];
uint32_t triggerLastChange[TRIGGER_COUNT];

struct SceneHandler {
  void (*init)();
  void (*update)(uint32_t);
};

namespace SparkleDigits {
  void init();
  void update(uint32_t now);
}

namespace BubbleDigits {
  void init();
  void update(uint32_t now);
}

namespace CometDigits {
  void init();
  void update(uint32_t now);
}

SceneHandler scenes[] = {
    {SparkleDigits::init, SparkleDigits::update},
    {BubbleDigits::init, BubbleDigits::update},
    {CometDigits::init, CometDigits::update},
};

const uint8_t SCENE_COUNT = sizeof(scenes) / sizeof(scenes[0]);
const char *sceneTitles[SCENE_COUNT] = {
    "Ogni",
    "Puzyr",
    "Kometa",
};

Button readButton();
void handleButtons(uint32_t now);
void switchScene(int8_t direction);
void refreshReward(uint32_t now);
void ensureBlankDisplay();
void updateMenuDisplay();
void toggleMenuVisibility(bool forceState);

void setup() {
  lcd.begin(16, 2);
  pinMode(BUTTON_PIN, INPUT);

  for (uint8_t i = 0; i < TRIGGER_COUNT; ++i) {
    pinMode(TRIGGER_PINS[i], INPUT_PULLUP);
    const uint8_t state = digitalRead(TRIGGER_PINS[i]);
    triggerStates[i] = state;
    triggerRawStates[i] = state;
    triggerLastChange[i] = millis();
  }

  randomSeed(analogRead(A7));

  lcd.clear();
  displayBlank = true;
}

void loop() {
  const uint32_t now = millis();
  handleButtons(now);
  refreshReward(now);

  if (menuVisible) {
    return;
  }

  if (!rewardActive) {
    ensureBlankDisplay();
    return;
  }

  if (autoScene && (now - lastSceneSwitch > AUTO_SWITCH_MS)) {
    switchScene(1);
    lastSceneSwitch = now;
  }

  if (sceneNeedsReset) {
    lcd.clear();
    displayBlank = false;
    scenes[sceneIndex].init();
    sceneNeedsReset = false;
    lastSceneSwitch = now;
  }

  scenes[sceneIndex].update(now);
}

Button readButton() {
  const int value = analogRead(BUTTON_PIN);
  if (value > 1000) {
    return Button::None;
  }
  if (value < 60) {
    return Button::Right;
  }
  if (value < 200) {
    return Button::Up;
  }
  if (value < 400) {
    return Button::Down;
  }
  if (value < 600) {
    return Button::Left;
  }
  if (value < 800) {
    return Button::Select;
  }
  return Button::None;
}

void handleButtons(uint32_t now) {
  static Button lastButton = Button::None;
  static uint32_t lastHandled = 0;
  static Button prevButton = Button::None;

  const Button button = readButton();

  if (!menuVisible && upPressCount > 0 && (now - firstUpTime) > UP_COMBO_WINDOW) {
    upPressCount = 0;
  }

  if (menuVisible) {
    if (button == Button::Select) {
      if (!selectHoldActive) {
        selectHoldActive = true;
        selectHoldUsed = false;
        selectHoldStart = now;
      } else if (!selectHoldUsed && (now - selectHoldStart) >= MENU_CLOSE_HOLD_MS) {
        toggleMenuVisibility(false);
        selectHoldActive = false;
        selectHoldUsed = true;
        lastButton = Button::None;
        prevButton = Button::None;
        return;
      }
    } else if (selectHoldActive && prevButton == Button::Select) {
      if (!selectHoldUsed) {
        autoScene = !autoScene;
        updateMenuDisplay();
      }
      selectHoldActive = false;
      selectHoldUsed = false;
    }

    if (button == Button::None) {
      lastButton = Button::None;
      prevButton = button;
      return;
    }

    if (button == lastButton && (now - lastHandled) < 250) {
      prevButton = button;
      return;
    }

    lastButton = button;
    lastHandled = now;

    switch (button) {
      case Button::Right:
        if (frameDelayMs > MIN_FRAME_DELAY + SPEED_STEP) {
          frameDelayMs -= SPEED_STEP;
        } else {
          frameDelayMs = MIN_FRAME_DELAY;
        }
        updateMenuDisplay();
        break;
      case Button::Left:
        if (frameDelayMs + SPEED_STEP < MAX_FRAME_DELAY) {
          frameDelayMs += SPEED_STEP;
        } else {
          frameDelayMs = MAX_FRAME_DELAY;
        }
        updateMenuDisplay();
        break;
      case Button::Up:
        switchScene(1);
        break;
      case Button::Down:
        switchScene(-1);
        break;
      case Button::Select:
        break;
      case Button::None:
      default:
        break;
    }

    prevButton = button;
    return;
  }

  if (button == Button::Up) {
    if (upPressCount == 0) {
      firstUpTime = now;
    } else if ((now - firstUpTime) > UP_COMBO_WINDOW) {
      upPressCount = 0;
      firstUpTime = now;
    }
    upPressCount++;
    if (upPressCount >= 5) {
      toggleMenuVisibility(true);
      lastButton = Button::None;
      prevButton = Button::None;
      return;
    }
  } else {
    if (button != Button::None) {
      upPressCount = 0;
    }
  }

  prevButton = button;
}

void switchScene(int8_t direction) {
  int16_t next = static_cast<int16_t>(sceneIndex) + direction;
  if (next < 0) {
    next = SCENE_COUNT - 1;
  } else if (next >= SCENE_COUNT) {
    next = 0;
  }
  sceneIndex = static_cast<uint8_t>(next);
  sceneNeedsReset = true;
  lastSceneSwitch = millis();
  if (menuVisible) {
    updateMenuDisplay();
  }
}

void refreshReward(uint32_t now) {
  bool triggered = false;
  for (uint8_t i = 0; i < TRIGGER_COUNT; ++i) {
    const uint8_t reading = digitalRead(TRIGGER_PINS[i]);
    if (reading != triggerRawStates[i]) {
      triggerRawStates[i] = reading;
      triggerLastChange[i] = now;
    }

    if (reading != triggerStates[i] && (now - triggerLastChange[i]) >= INPUT_DEBOUNCE_MS) {
      triggerStates[i] = reading;
      triggered = true;
    }
  }

  if (triggered) {
    rewardUntil = now + REWARD_DURATION_MS;
    rewardActive = true;
    sceneIndex = (sceneIndex + 1) % SCENE_COUNT;
    sceneNeedsReset = true;
    displayBlank = false;
    lastSceneSwitch = now;
  } else if (rewardActive && now > rewardUntil) {
    rewardActive = false;
  }
}

void ensureBlankDisplay() {
  if (!displayBlank && !menuVisible) {
    lcd.clear();
    displayBlank = true;
  }
}

void updateMenuDisplay() {
  if (!menuVisible) {
    return;
  }
  char line1[17];
  char line2[17];
  snprintf(line1, sizeof(line1), "Scena %u %s", static_cast<unsigned>(sceneIndex + 1), sceneTitles[sceneIndex]);
  snprintf(line2, sizeof(line2), "Delay:%3ums Auto:%c", static_cast<unsigned>(frameDelayMs), autoScene ? 'Y' : 'N');

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1);
  lcd.setCursor(0, 1);
  lcd.print(line2);
  displayBlank = false;
}

void toggleMenuVisibility(bool forceState) {
  menuVisible = forceState;
  upPressCount = 0;
  firstUpTime = 0;
  selectHoldActive = false;
  selectHoldUsed = false;
  if (menuVisible) {
    updateMenuDisplay();
  } else {
    lcd.clear();
    displayBlank = !rewardActive;
    sceneNeedsReset = rewardActive;
  }
}

namespace SparkleDigits {
  static uint8_t life[2][16];
  static char digits[2][16];
  static uint32_t lastFrame;

  void init() {
    for (uint8_t row = 0; row < 2; ++row) {
      for (uint8_t col = 0; col < 16; ++col) {
        digits[row][col] = static_cast<char>('0' + random(0, 10));
        life[row][col] = random(0, 2) ? random(2, 7) : 0;
      }
    }
    lastFrame = millis();

    for (uint8_t row = 0; row < 2; ++row) {
      lcd.setCursor(0, row);
      for (uint8_t col = 0; col < 16; ++col) {
        const char symbol = life[row][col] ? digits[row][col] : ' ';
        lcd.write(symbol);
      }
    }
  }

  void update(uint32_t now) {
    if (now - lastFrame < frameDelayMs) {
      return;
    }
    lastFrame = now;

    for (uint8_t row = 0; row < 2; ++row) {
      lcd.setCursor(0, row);
      for (uint8_t col = 0; col < 16; ++col) {
        uint8_t &cellLife = life[row][col];
        if (cellLife > 0) {
          cellLife--;
        } else if (random(0, 100) < 25) {
          cellLife = random(3, 8);
          digits[row][col] = static_cast<char>('0' + random(0, 10));
        }
        const char symbol = cellLife ? digits[row][col] : ' ';
        lcd.write(symbol);
      }
    }
  }
} // namespace SparkleDigits

namespace BubbleDigits {
  struct Bubble {
    bool active;
    int8_t column;
    int8_t row;
    uint8_t frame;
    char digit;
  };

  static Bubble bubbles[6];
  static uint32_t lastFrame;

  const uint8_t WAVES[8] = {0b00000, 0b00000, 0b10101, 0b01010, 0b00100, 0b01010, 0b10101, 0b00000};

  void resetBubbles() {
    for (uint8_t i = 0; i < 6; ++i) {
      bubbles[i].active = false;
      bubbles[i].column = 0;
      bubbles[i].row = 1;
      bubbles[i].frame = 0;
      bubbles[i].digit = '0';
    }
  }

  void init() {
    lcd.createChar(0, const_cast<uint8_t *>(WAVES));
    resetBubbles();

    lcd.setCursor(0, 0);
    for (uint8_t col = 0; col < 16; ++col) {
      lcd.write(' ');
    }
    lcd.setCursor(0, 1);
    for (uint8_t col = 0; col < 16; ++col) {
      lcd.write(static_cast<uint8_t>(0));
    }

    lastFrame = millis();
  }

  void update(uint32_t now) {
    if (now - lastFrame < frameDelayMs + 80) {
      return;
    }
    lastFrame = now;

    char topRow[16];
    char bottomRow[16];

    for (uint8_t col = 0; col < 16; ++col) {
      topRow[col] = ' ';
      bottomRow[col] = static_cast<char>(0);
    }

    for (uint8_t i = 0; i < 6; ++i) {
      Bubble &bubble = bubbles[i];

      if (!bubble.active) {
        if (random(0, 100) < 12) {
          bubble.active = true;
          bubble.column = random(0, 16);
          bubble.row = 1;
          bubble.frame = 0;
          bubble.digit = static_cast<char>('0' + random(0, 10));
        }
      }

      if (!bubble.active) {
        continue;
      }

      if (bubble.row == 1) {
        bottomRow[bubble.column] = bubble.digit;
      } else {
        topRow[bubble.column] = bubble.digit;
      }

      bubble.frame++;
      if (bubble.frame >= 2) {
        bubble.frame = 0;
        if (bubble.row == 1) {
          bubble.row = 0;
        } else {
          bubble.active = false;
        }
      }
    }

    lcd.setCursor(0, 0);
    for (uint8_t col = 0; col < 16; ++col) {
      lcd.write(topRow[col]);
    }
    lcd.setCursor(0, 1);
    for (uint8_t col = 0; col < 16; ++col) {
      lcd.write(bottomRow[col]);
    }
  }
} // namespace BubbleDigits

namespace CometDigits {
  static int8_t position;
  static uint8_t headDigit;
  static uint32_t lastFrame;
  static uint8_t messageShift;

  const char MESSAGE[] = "1234567890 9876543210   ";
  const uint8_t MESSAGE_LEN = sizeof(MESSAGE) - 1;

  void init() {
    position = -4;
    headDigit = 0;
    messageShift = 0;
    lastFrame = millis();
  }

  void update(uint32_t now) {
    if (now - lastFrame < frameDelayMs) {
      return;
    }
    lastFrame = now;

    char topRow[16];
    for (uint8_t col = 0; col < 16; ++col) {
      topRow[col] = ' ';
    }

    for (uint8_t i = 0; i < 4; ++i) {
      int8_t pos = position - i;
      if (pos >= 0 && pos < 16) {
        uint8_t digit = (headDigit + 10 - i) % 10;
        topRow[pos] = static_cast<char>('0' + digit);
      }
    }

    lcd.setCursor(0, 0);
    for (uint8_t col = 0; col < 16; ++col) {
      lcd.write(topRow[col]);
    }

    char bottomRow[17];
    for (uint8_t col = 0; col < 16; ++col) {
      uint8_t idx = (messageShift + col) % MESSAGE_LEN;
      bottomRow[col] = MESSAGE[idx];
    }
    bottomRow[16] = '\0';

    lcd.setCursor(0, 1);
    lcd.print(bottomRow);

    position++;
    if (position > 18) {
      position = -4;
    }

    headDigit = (headDigit + 1) % 10;
    messageShift = (messageShift + 1) % MESSAGE_LEN;
  }
} // namespace CometDigits


