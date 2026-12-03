#include <math.h>

// motor pins
const int A_1B = 5;
const int A_1A = 6;
const int B_1B = 9;
const int B_1A = 10;

// ultrasonic
const int FRONT_TRIG = 11;
const int FRONT_ECHO = 12;

const int BR_TRIG = 8;
const int BR_ECHO = 7;

const int FR_TRIG = A5;
const int FR_ECHO = A4;

// ir sensors
const int IR_LEFT = 4;
const int IR_RIGHT = 3;

// start flag
bool Starting = true;

// ultrasonic median filter

float frontWindow[3] = {100, 100, 100};
int frontIndex = 0;

float brWindow[3] = {100,100,100};
int brIndex = 0;

float frWindow[3] = {100,100,100};
int frIndex = 0;

float frontFiltered = 100;

// wall following
const float DESIRED_DISTANCE = 19.0;

const float SENSOR_SPACING = 13.0;

const float KP = 13.0;
const float KI = 0.15;

float integral = 0.0;
unsigned long previousTime = 0;



enum WallColour
{
  NA,
  BLACK,
  WHITE
};


WallColour wallOnRight = NA;
WallColour wallInFront = NA;

// states
enum State
{
  //states for turning
  RotateLeft,

  //starting from anywhere
  Pause,//for pausing before starting & also when on a checkpoint 
  FindClosestWall, //does a 360 to find the closest wall while tracking rotation of each position, then faces the wall
  ApproachWall, //go to wall
  ReadWall, //This is were we get reading of wall colour after finding first wall  //GET READING OF WALL COLOUR & set current to that wall
  OrientWall, //fix orientation to be close to parrallel to wall

  //important
  FollowWall, // follow wall to a corner to localize

  //assuming bot is now in a corner
  Localize, // find where bot is
  GoToWayPoint, // after localizing go to checkpoint
  Stopped // after finding 3 checkpoints stop
};

//NOTE: SINCE OUR BOT GOES AROUND CC WHEN IT HITS A CORNER IF THE WALL INFRONT IS BLACK THE BOT IS ON A CHECKPOINT
enum Location
{
  UNKNOWN,

  WHITE_WHITE,
  BLACK_BLACK,

  FBLACK_RWHITE, //has checkpoint
  FWHITE_RBLACK
};


Location currentLocation = UNKNOWN;
State currentState = Pause;


int wayPointsVisited = 0;

//filtering
//median
float median3(float a, float b, float c)
{
  if(a > b)
  {
    float temp = a;
    a = b;
    b = temp;
  }

  if(b > c)
  {
    float temp = b;
    b = c;
    c = temp;
  }

  if(a > b)
  {
    float temp = a;
    a = b;
    b = temp;
  }

  return b;
}
//ir helpers
WallColour readWallColour(int sensorPin)
{
    if(digitalRead(sensorPin) == HIGH)
        return BLACK;
    else
        return WHITE;
}


//front wall read function
WallColour readFrontWall()
{
    int whiteCount = 0;

    //help filter noise
    for(int i = 0; i < 5; i++)
    {
        WallColour leftWall =
            readWallColour(IR_LEFT);

        WallColour rightWall =
            readWallColour(IR_RIGHT);

        if(
            leftWall == WHITE ||
            rightWall == WHITE
        )
        {
            whiteCount++;
        }

        delay(5);
    }

    if(whiteCount >= 3)
    {
        return WHITE;
    }

    return BLACK;
}

//filter
float filterFrontUltrasonic()
{
  float reading =
    readUltrasonic(
      FRONT_TRIG,
      FRONT_ECHO
    );

  if(reading > 0)
  {
    frontWindow[frontIndex] =
      reading;

    frontIndex =
      (frontIndex + 1) % 3;
  }

  return median3(
    frontWindow[0],
    frontWindow[1],
    frontWindow[2]
  );
}

float filterBRUltrasonic()
{
    float reading =
        readUltrasonic(
            BR_TRIG,
            BR_ECHO
        );

    if(reading > 0)
    {
        brWindow[brIndex] = reading;
        brIndex = (brIndex + 1) % 3;
    }

    return median3(
        brWindow[0],
        brWindow[1],
        brWindow[2]
    );
}

float filterFRUltrasonic()
{
    float reading =
        readUltrasonic(
            FR_TRIG,
            FR_ECHO
        );

    if(reading > 0)
    {
        frWindow[frIndex] = reading;

        frIndex =
            (frIndex + 1) % 3;
    }

    return median3(
        frWindow[0],
        frWindow[1],
        frWindow[2]
    );
}

// ------------------------------------
// ultrasonic helper
// ------------------------------------

float readUltrasonic(int trigPin, int echoPin)
{
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);

  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);

  digitalWrite(trigPin, LOW);

  long duration = pulseIn(echoPin, HIGH, 30000);

  if(duration == 0)
  {
    return -1.0;
  }

  return duration * 0.0343 / 2.0;
}

// ------------------------------------
// motor helpers
// ------------------------------------

bool leftSeesBlack()
{
    return digitalRead(IR_LEFT) == HIGH;
}

bool rightSeesBlack()
{
    return digitalRead(IR_RIGHT) == HIGH;
}

void setMotorSpeed(int leftSpeed, int rightSpeed)
{
  leftSpeed = constrain(leftSpeed, -255, 255);
  rightSpeed = constrain(rightSpeed, -255, 255);

  if(leftSpeed >= 0)
  {
    analogWrite(A_1B, 0);
    analogWrite(A_1A, leftSpeed);
  }
  else
  {
    analogWrite(A_1A, 0);
    analogWrite(A_1B, -leftSpeed);
  }

  if(rightSpeed >= 0)
  {
    analogWrite(B_1B, rightSpeed);
    analogWrite(B_1A, 0);
  }
  else
  {
    analogWrite(B_1B, 0);
    analogWrite(B_1A, -rightSpeed);
  }
}

void stopRobot()
{
  setMotorSpeed(0, 0);
}

void turnLeft()
{
  setMotorSpeed(160, -160);
}

void moveForward()
{
  setMotorSpeed(200, 200);
}

// ------------------------------------
// localization
// ------------------------------------

void localizeRobot(){
  stopRobot();

  //sensor readings and assigning wall orientation to colour
  wallOnRight = wallInFront;

  wallInFront = readFrontWall();

  //wall combinations
  if(
    wallInFront == WHITE &&
    wallOnRight == WHITE
  )
  {
    currentLocation = WHITE_WHITE;
  }
  else if(
    wallInFront == BLACK &&
    wallOnRight == BLACK
  )
  {
    currentLocation = BLACK_BLACK;
  }
  else if(
    wallInFront == BLACK &&
    wallOnRight == WHITE
  )
  {
    currentLocation = FBLACK_RWHITE;
  }
  else if(
    wallInFront == WHITE &&
    wallOnRight == BLACK
  )
  {
    currentLocation = FWHITE_RBLACK;
  }

  //debugging messages
  Serial.print("Right Wall: ");
  Serial.println(
      wallOnRight == BLACK ?
      "BLACK" : "WHITE"
  );

  Serial.print("Front Wall: ");
  Serial.println(
      wallInFront == BLACK ?
      "BLACK" : "WHITE"
  );

  Serial.print("Location: ");

switch(currentLocation)
{
    case WHITE_WHITE:
        Serial.println("WHITE_WHITE");
        break;

    case BLACK_BLACK:
        Serial.println("BLACK_BLACK");
        break;

    case FBLACK_RWHITE:
        Serial.println("FBLACK_RWHITE");
        break;

    case FWHITE_RBLACK:
        Serial.println("FWHITE_RBLACK");
        break;

    default:
        Serial.println("UNKNOWN");
        break;
  }

  //go to point
  currentState = GoToWayPoint;
}

// ------------------------------------
// wall following
// ------------------------------------
void followWallForward()
{
    
    float frontRight =
        filterFRUltrasonic();

    float backRight =
        filterBRUltrasonic();

    if(frontRight < 0 || backRight < 0)
    {
        moveForward();
        return;
    }

    unsigned long now = millis();

    float dt =
        (now - previousTime) / 1000.0;

    previousTime = now;

    if(dt <= 0)
    {
        dt = 0.01;
    }

    // Distance from wall
    float wallDistance =
        (frontRight + backRight) / 2.0;

    // Robot angle relative to wall
    float theta =
        atan(
            (frontRight - backRight)
            / SENSOR_SPACING
        );

    float distanceError =
        DESIRED_DISTANCE -
        wallDistance;

    float headingError =
        -theta;

    // Combined error
    float error =
        distanceError +
        (10.0 * headingError);

    // PI controller
    integral += error * dt;

    integral =
        constrain(
            integral,
            -50,
            50
        );

    float control =
        KP * error +
        KI * integral;

    const int BASE_SPEED = 180;
    const int MIN_SPEED = 150;

    control =
        constrain(
            control,
            -80,
            80
        );

    int leftMotor =
        BASE_SPEED + control;

    int rightMotor =
        BASE_SPEED - control;

    leftMotor =
        constrain(
            leftMotor,
            MIN_SPEED,
            255
        );

    rightMotor =
        constrain(
            rightMotor,
            MIN_SPEED,
            255
        );

    setMotorSpeed(
        leftMotor,
        rightMotor
    );

    Serial.print("FR: ");
    Serial.print(frontRight);

    Serial.print(" BR: ");
    Serial.print(backRight);

    Serial.print(" Dist: ");
    Serial.print(wallDistance);

    Serial.print(" Error: ");
    Serial.println(error);
}

void followWall()
{
    // Corner detected
    if(frontFiltered < 16)
    {
        stopRobot();

        Serial.println("Corner Found");

        currentState = Localize;
        return;
    }

    followWallForward();

    
}
// ------------------------------------
// waypoint navigation
// ------------------------------------

bool atBlackCheckpoint()
{
    return
        frontFiltered >= 19 &&
        frontFiltered <= 26;
}

bool whiteCheckpointTimerStarted = false;
unsigned long whiteCheckpointStartTime = 0;

//calculated how long to drive
bool atWhiteCheckpoint()
{
    const int maxTime = 2300;//in ms
    if(!whiteCheckpointTimerStarted)
    {
        whiteCheckpointTimerStarted = true;
        whiteCheckpointStartTime = millis();
    }



    return millis() - whiteCheckpointStartTime >= maxTime ;
}


void reachedCheckpoint()
{
    stopRobot();

    wayPointsVisited++;

    if(wayPointsVisited >= 3)
    {
        currentState = Stopped;
    }
    else
    {
        currentState = Pause;
    }
}
void backupToBlackCheckpoint()
{
    const int motorSpeed = 180;

    if(!atBlackCheckpoint())
    {
        setMotorSpeed(
            -motorSpeed,
            -motorSpeed
        );
    }
    else
    {
        reachedCheckpoint();
    }
}
bool whiteCheckpointVisited = false;
bool turningToWhiteCheckpoint = true;

bool whiteTurnStarted = false;
unsigned long whiteTurnStartTime = 0;

void goToWaypoint(){
    const int motorSpeed = 180;

    switch(currentLocation)
    {
        case BLACK_BLACK:
        case FBLACK_RWHITE:
            backupToBlackCheckpoint();
            break;

        case WHITE_WHITE:

          
            currentState = RotateLeft;
            

            break;

        case FWHITE_RBLACK:

          if(whiteCheckpointVisited)
          {
              currentState = RotateLeft;
          }
          else
          {
              // Phase 1: 
              // Force a left turn first
              if(turningToWhiteCheckpoint)
              {
                  if(!whiteTurnStarted)
                  {
                      whiteTurnStarted = true;
                      whiteTurnStartTime = millis();
                  }

                  if(millis() - whiteTurnStartTime < 250)
                  {
                      setMotorSpeed(
                          motorSpeed,
                          -motorSpeed
                      );

                      return;
                  }
                  else
                  {
                      if(isParallelToWall())
                      {
                          stopRobot();

                          whiteTurnStarted = false;

                          turningToWhiteCheckpoint = false;
                      }
                      else
                      {
                          // Stutter left turn
                          setMotorSpeed(
                              motorSpeed,
                              -motorSpeed
                          );

                          delay(100);

                          stopRobot();

                          delay(100);
                      }
                  }
              }
              // Phase 2:
              // Drive to checkpoint
              else
              {
                  if(!atWhiteCheckpoint())
                  {
                      followWallForward();
                  }
                  else
                  {
                      whiteCheckpointVisited = true;

                      whiteTurnStarted = false;
                      turningToWhiteCheckpoint = true;

                      reachedCheckpoint();
                  }
              }
          }

          break;

        default:

            stopRobot();

            break;
    }
}


bool leftTurnStarted = false;
unsigned long leftTurnStartTime = 0;

void rotateLeft()
{
    if(!leftTurnStarted)
    {
        leftTurnStarted = true;
        leftTurnStartTime = millis();
    }

    // turn for a while so we leave the old wall orientation
    if(millis() - leftTurnStartTime < 300)
    { 
        setMotorSpeed(
            180,
            -180
        );

        return;
    }

    // begin searching for the new wall
    if(isParallelToWall())
    {
        stopRobot();

        leftTurnStarted = false;

        currentState = FollowWall;

        return;
    }

    // stutter turn like orientWall()
    setMotorSpeed(
        180,
        -180
    );

    delay(100);

    stopRobot();

    delay(200);
}



// setup
void setup()
{
  Serial.begin(9600);

  pinMode(A_1B, OUTPUT);
  pinMode(A_1A, OUTPUT);
  pinMode(B_1B, OUTPUT);
  pinMode(B_1A, OUTPUT);

  pinMode(FRONT_TRIG, OUTPUT);
  pinMode(FRONT_ECHO, INPUT);

  pinMode(BR_TRIG, OUTPUT);
  pinMode(BR_ECHO, INPUT);

  pinMode(IR_LEFT, INPUT);
  pinMode(IR_RIGHT, INPUT);

  pinMode(FR_TRIG, OUTPUT);
  pinMode(FR_ECHO, INPUT);
  previousTime = millis();

}

// approach wall
void approachWall(){
  if(frontFiltered > 17)
  {
      moveForward();
      
  }
  else
  {
      stopRobot();

      currentState = ReadWall;
  }
}
void readWall(){
  //THIS STATE IS A ONE AND DONE SO WE KEEP PREVIOUS COLOUR (RIGHT WALL) AS NA & WE NEVER RUN THIS AGAIN

  wallInFront = readFrontWall();

  Serial.print("Front Wall: ");
  Serial.println(
      wallInFront == BLACK ?
      "BLACK" : "WHITE"
  );
  currentState = OrientWall;
  
  
}
int closestDistance = 1000;
int closestStep = 0;

void findClosestWall()
{
  const int motor_speed = 175;
  const int TOTAL_STEPS = 21;

  closestDistance = 1000;
  closestStep = 0;

  for(int step = 0;
      step < TOTAL_STEPS;
      step++)
  {
    //using a median filter so to avoid using old samples we read multiple times
    for(int i = 0; i < 3; i++)
    {
        frontFiltered =
            filterFrontUltrasonic();

        delay(5);
    }

    if(
      frontFiltered > 0 &&
      frontFiltered < closestDistance
    )
    {
      closestDistance =
        frontFiltered;

      closestStep =
        step;
    }

    setMotorSpeed(
      motor_speed,
      -motor_speed
    );

    delay(100);  

    stopRobot();

    delay(150);
  }

  Serial.print(
    "Closest Distance: "
  );
  Serial.println(
    closestDistance
  );

  Serial.print(
    "Closest Step: "
  );
  Serial.println(
    closestStep
  );

  // rotate back to closest wall

  
  for(int step = 0;
      step < closestStep;
      step++)
  {
    setMotorSpeed(
      motor_speed,
      -motor_speed
    );

    delay(100);

    stopRobot();

    delay(120);
  }
  
  

  currentState =
    ApproachWall;
}
void pause(unsigned long pauseTime = 3){
  stopRobot();
  delay(pauseTime * 1000);

  if (Starting) {
    Starting = false;
    currentState = FindClosestWall;
  }
  else if (currentLocation == FWHITE_RBLACK){
    currentState = FollowWall;
  }
  else{
    currentState = RotateLeft;
  }
}

bool isParallelToWall()
{
    float frDistance = filterFRUltrasonic();
    float brDistance = filterBRUltrasonic();

//3 window size so it doesnt use old data
    for(int i = 0; i < 3; i++)
    {
        frDistance = filterFRUltrasonic();
        brDistance = filterBRUltrasonic();

        delay(20);
    }

    float averageDistance =
        (frDistance + brDistance) / 2.0;

    return
        averageDistance < 30 &&
        abs(frDistance - brDistance) < 3;
}

bool orientStarted = false;
unsigned long orientStartTime = 0;
void orientWall()
{
    if(!orientStarted)
    {
        orientStarted = true;
        orientStartTime = millis();
    }

    // Force turn first so we get away from
    // the old orientation and refresh readings
    if(millis() - orientStartTime < 250)
    {
        setMotorSpeed(
            180,
            -180
        );

        return;
    }

    // Now start checking
    if(isParallelToWall())
    {
        stopRobot();

        orientStarted = false;

        Serial.println("Wall Oriented");

        currentState = FollowWall;

        return;
    }

    // Stutter turning
    setMotorSpeed(
        180,
        -180
    );

    delay(100);

    stopRobot();

    delay(100);
}// ------------------------------------
// loop
// ------------------------------------
void loop()
{
  frontFiltered = filterFrontUltrasonic();

  Serial.print("Front Raw: ");
  Serial.print(
    readUltrasonic(
      FRONT_TRIG,
      FRONT_ECHO
    )
  );

  Serial.print("  Front Filtered: ");
  Serial.println(frontFiltered);

  Serial.print("State: ");
  switch(currentState)
{
  case RotateLeft:
    Serial.print("RotateLeft");
    break;
  case Pause:
      Serial.print("Pause");
      break;
  case FindClosestWall:
    Serial.print("FindClosestWall");
    break;
  case ApproachWall:
    Serial.print("ApproachWall");
    break;
  case ReadWall:
    Serial.print("ReadWall");
    break;
  case OrientWall:
    Serial.print("OrientWall");
    break;

  case Localize:
    Serial.print("Localize");
    break;

  case FollowWall:
    Serial.print("FollowWall");
    break;

  case GoToWayPoint:
    Serial.print("GoToWayPoint");
    break;

  case Stopped:
    Serial.print("Stopped");
    break;
}

  frontFiltered = filterFrontUltrasonic();
  switch(currentState)
  {
    case RotateLeft:
      rotateLeft();
      break;
    case Pause:
      pause();
      break;
    case FindClosestWall:
      findClosestWall();
      break;
    case ApproachWall:
      approachWall();
      break;
    case ReadWall:
      readWall();
      break;
    case OrientWall:
      orientWall();
      break;

    case Localize:
      localizeRobot();
      break;

    case FollowWall:
      followWall();
      break;

    case GoToWayPoint:
      goToWaypoint();
      break;

    case Stopped:
      stopRobot();
      break;
  }
}