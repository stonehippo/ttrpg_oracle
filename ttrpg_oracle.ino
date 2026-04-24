#include <avr/pgmspace.h>
#include "TimingHelpers.h"

#include <LiquidCrystal.h>
#include <EnableInterrupt.h>

// 16x2 LCD display
LiquidCrystal lcd(7, 6, 5, 4, 3, 2);

// Value that we'll use to generate entropy and seed the PRNG
int seed = 0;
int seedPressCount = 0;
bool seeded = false;

// LED is PWM-able
const int LED_PIN = 9;

// button pin names for interrupts
// The button interface is a Smartmaker 5A5, connected to the analog input pins (annoying, but it works)
enum Buttons {
  CENTER = 14,
  UP,
  LEFT,
  DOWN,
  RIGHT
};

// see https://cdn.sparkfun.com/assets/0/6/8/e/d/GDM1602K-Extended.pdf for LCD character codes
const byte RIGHT_ARROW = 0b01111110;
const byte LEFT_ARROW = 0b01111111;
const byte ALPHA PROGMEM = 0b11100000;
const byte OMEGA PROGMEM = 0b11110100;

// custom characters
enum CustomChars {
  EYE_OPEN_LEFT = 0,
  EYE_OPEN_RIGHT,
  EYE_CLOSED_LEFT,
  EYE_CLOSED_RIGHT
};
const byte eyeOpenLeft[8] = {
  0b00010,
  0b01011,
  0b10100,
  0b01011,
  0b10010,
  0b01011,
  0b00100,
  0b00011
};

const byte eyeOpenRight[8] = {
  0b01000,
  0b11010,
  0b00101,
  0b11010,
  0b01001,
  0b11010,
  0b00100,
  0b11000
};

// menu modes
enum ModeNames {
  ROLL2D6 = 0,
  EIGHT_BALL,
  BASIC_ORACLE,
  SCALE_ORACLE,
  ADVANCED_ORACLE
};
const char mode0[] PROGMEM = "Roll 2D6";
const char mode1[] PROGMEM = "Mystic 8 Ball";
const char mode2[] PROGMEM = "Basic Oracle";
const char mode3[] PROGMEM = "Scale Oracle";
const char mode4[] PROGMEM = "Advanced Oracle";
const char *const modes[5] PROGMEM = {
  mode0,
  mode1,
  mode2,
  mode3,
  mode4,
};

int currentMode = 0;
const int MAX_MODE = 4;

// set up a timer for non-blocking animation of the LED
long ledPulseAnimation = 0;

// current brightness of the LED (to enable pulsing); see the helpers for a little more detail
const float START_RADIAN PROGMEM = 4.712; // Start at the mid-point of the sine wave (all the way off)
const float MAX_RADIAN PROGMEM = 10.995;
const float RADIAN_STEP PROGMEM = 0.000225; // how many radians do we step the sine wave per loop? optimized for 3.3v, 8mHz at 0.00045; set to 0.000225 for a 16mHz Arduino
const float SIN_OFFSET PROGMEM = 127.5; // the offset to map the sin values back to 0-255 for analogWrite
float ledBrightness = START_RADIAN;

// set up another timer for non-blocking soothsaying
long timerOracle = 0;

// Magic 8 ball answers
// Affirmative answers
const char eightball0[] PROGMEM =  "It is certain";
const char eightball1[] PROGMEM  = "It is decidedly so";
const char eightball2[] PROGMEM  = "Without a doubt";
const char eightball3[] PROGMEM  = "Yes definitely";
const char eightball4[] PROGMEM  = "You may rely on it";
const char eightball5[] PROGMEM  = "As I see it, yes";
const char eightball6[] PROGMEM  = "Most likely";
const char eightball7[] PROGMEM  = "Outlook good";
const char eightball8[] PROGMEM  = "Yes";
const char eightball9[] PROGMEM  = "Signs point to yes";

// Neutral answer
const char eightball10[] PROGMEM  = "Reply hazy, try again";
const char eightball11[] PROGMEM  = "Ask again later";
const char eightball12[] PROGMEM  = "Better not tell you now";
const char eightball13[] PROGMEM  = "Cannot predict now";
const char eightball14[] PROGMEM  = "Concentrate and ask again";

// Negative answers
const char eightball15[] PROGMEM  = "Don't count on it";
const char eightball16[] PROGMEM  = "My reply is no";
const char eightball17[] PROGMEM  = "My sources say no";
const char eightball18[] PROGMEM  = "Outlook not so good";
const char eightball19[] PROGMEM  = "Very doubtful";

const char *const eightBallAnswers[20] PROGMEM = {
  eightball0,
  eightball1,
  eightball2,
  eightball3,
  eightball4,
  eightball5,
  eightball6,
  eightball7,
  eightball8,
  eightball9,
  eightball10,
  eightball11,
  eightball12,
  eightball13,
  eightball14,
  eightball15,
  eightball16,
  eightball17,
  eightball18,
  eightball19
};

char buffer[32];
 
boolean oracleFlag = false;
const int ORACLE_TIMEOUT PROGMEM = 15000;

void beginBreathing() {
  ledBrightness = START_RADIAN;
}

void breath() {
  if (ledBrightness < MAX_RADIAN) {
    ledBrightness = ledBrightness + RADIAN_STEP;
  } else {
    beginBreathing();
  }
  int currentBrightness = sin(ledBrightness) * SIN_OFFSET + SIN_OFFSET;
  analogWrite(LED_PIN, currentBrightness);
}

// Before we use the PRNG with random(), we need to seed it.
// We'll use three randomly timed button presses from the user a source of entropy
// This is better than something like analogRead() on a floating pin;
// it has a wider range of possible seeds. It also is required for this device,
// since the buttons are connected to the analog inputs, so they aren't floating!
void seedPRNG() {
  lcd.clear();
  lcd.print(F("Seeding PRNG..."));
  seed = seed + micros();
  seedPressCount = seedPressCount + 1;
  if (seedPressCount == 3) {
    seeded = true;
    randomSeed(seed);
    lcd.clear();
    lcd.print(F("Seeded!"));
  } else {
    lcd.setCursor(0, 1);
    lcd.print(F("Press another!"));
  }
}

void intro() {
  lcd.clear();
  lcd.print(F(" Welcome To The"));
  lcd.setCursor(2, 1);
  lcd.write(byte(EYE_OPEN_LEFT));
  lcd.write(byte(EYE_OPEN_RIGHT));
  lcd.print(F(" Oracle "));
  lcd.write(byte(EYE_OPEN_LEFT));
  lcd.write(byte(EYE_OPEN_RIGHT));

  delay(3000); // We'll use a blocking timeout here, since we don't want any user input at this point anyway
  enableModeMenuButtons();
  displayModeMenu();
}

// set up the left and right buttons to move through the modes and center to select
void enableModeMenuButtons() {
  enableInterrupt(RIGHT, nextMode, FALLING);
  enableInterrupt(LEFT, previousMode, FALLING);
  enableInterrupt(CENTER, selectMode, FALLING);
}

void disableModeMenuButtons() {
  disableInterrupt(RIGHT);
  disableInterrupt(LEFT);
  disableInterrupt(CENTER);  
}

// set up the center button to continuously run the current oracle mode, and left to exit back to the menu
void enableOracleButtons() {
  enableInterrupt(CENTER, trigger, FALLING);
  enableInterrupt(LEFT, disableOracleButtons, FALLING);
}

void disableOracleButtons() {
  disableInterrupt(CENTER);
  disableInterrupt(LEFT);
  oracleFlag = false;
  displayModeMenu();
  enableModeMenuButtons();
}

void displayModeMenu() {
  lcd.clear();
  lcd.write(byte(LEFT_ARROW));
  lcd.print(F("choose wisely!"));
  lcd.write(byte(RIGHT_ARROW));
  lcd.setCursor(0, 1);
  strcpy_P(buffer, (char *)pgm_read_ptr(&(modes[currentMode])));
  lcd.print(buffer);
}

void nextMode(){
  if (currentMode < MAX_MODE) {
    currentMode = currentMode + 1;
  } else {
    currentMode = 0;
  }
  displayModeMenu();
}

void previousMode() {
  if (currentMode > 0) {
    currentMode = currentMode - 1;
  } else {
    currentMode = MAX_MODE;
  }
  displayModeMenu();
}

void selectMode() {
  trigger();
  disableModeMenuButtons();
  enableOracleButtons();
}


void trigger() {
  oracleFlag = true;
}

// Time for the oracle to soothsay...but how?
void oraclize() {
  switch(currentMode) {
    case ROLL2D6:
      roll2d6();
      break;
    case EIGHT_BALL:
      eightBall();
      break;
    case BASIC_ORACLE:
      lcd.clear();
      lcd.print(F("The Oracle says:"));
      lcd.setCursor(0, 1);
      lcd.print(basicOracle());
      break;
    case SCALE_ORACLE:
      scaleOracle();
      break;
    case ADVANCED_ORACLE:
      advancedOracle();
      break;
    default:
      break;
  }
}

// Role some number of dice with a given number of sides
int roll(int count, int sides) {
  int sum = 0;
  for (int i = 0; i < count; i++) {
    sum = sum + random(1,sides);
  }
  return sum;
}

// roll a common dice combo
void roll2d6() {
  lcd.clear();
  lcd.print(F("2d6 roll: "));
  lcd.print(roll(2, 6));
}

// TTRPG Solo Play Oracles - based on the STORYTELLER RPG

// based on the STORYTELLER RPG basic oracle
// role two d6, with one value as the "yes" and the other as the "no" die
// if "yes" is greater than "no", it's a "yes" result
// if "yes" is less than "no", it's a "no" result
// if "yes" and "no" are equal, it's an "uncertain" result
String basicOracle() {
  int yes = roll(1,6);
  int no = roll(1,6);

  if (yes > no) {
    return "yes";
  } else if (yes < no) {
    return "no";
  } else {
    return "uncertain";
  }
}

void scaleOracle() {
  lcd.clear();
  lcd.print("Caution:");
  lcd.setCursor(0, 1);
  lcd.print("Work Zone");
}

void advancedOracle() {
  lcd.clear();
  lcd.print("!!This is a");
  lcd.setCursor(0, 1);
  lcd.print("hardhat area!!");
}

// A digital version of the old Magic 8 Ball
void eightBall() {
  int side = random(20);
  strcpy_P(buffer, (char *)pgm_read_ptr(&(eightBallAnswers[side])));

  lcd.clear();
  int size = strlen(buffer);
  if (size <= 16) {
    lcd.print(buffer);
  } else {
    // split the message across two lines
    // FIX NEEDED: if the second to last character of the first line is a space, the last character of the first line needs to be moved to the second line
    int breakpoint = 16;
    if (buffer[14] == ' ') {
      breakpoint = 15;
    }
    char firstLine[breakpoint];
    int overflow = size - 16;
    if (buffer[14] != ' ') {
        memcpy(firstLine, &buffer[0], 17);
    } else {
      overflow = overflow + 1;
        memcpy(firstLine, &buffer[0], 15);
        firstLine[15] = '\0';
    }
    lcd.print(firstLine);
    char secondLine[overflow];
    if (buffer[14] != ' ') {
      memcpy(secondLine, &buffer[16], overflow + 1);
    } else {
      memcpy(secondLine, &buffer[15], overflow + 1);
    }

    lcd.setCursor(0, 1);
    lcd.print(secondLine);
  }
}

void setup() {
  // Serial.begin(115200);
  lcd.begin(16,2);

  lcd.createChar(EYE_CLOSED_LEFT, eyeOpenLeft);
  lcd.createChar(EYE_OPEN_RIGHT, eyeOpenRight);

  beginBreathing();
  intro();
}

// do a little work, including animating the LCD,
// checking to see if it time for the oracle to act,
// and reseting to the menu.
void loop() {
  breath();
    if (oracleFlag) { // should the oracle speak?
      // Serial.println(F("Firing up the oracle"));
      startTimer(timerOracle);
      oraclize(); // what is the oracle being asked to do?
      oracleFlag = false; // let the system know that the oracle has spoken!
    }
    // check the non-blocking timer on the Oracle's action and reset if it has been a while
    if (isTimerRunning(timerOracle)) {
      if (isTimerExpired(timerOracle, ORACLE_TIMEOUT)) {
        displayModeMenu();
        enableModeMenuButtons();
        clearTimer(timerOracle);
      }
    }
}
