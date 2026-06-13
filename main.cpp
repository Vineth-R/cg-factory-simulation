// Factory Automation & Robotics — OpenGL Animation
// Build (Windows): Visual Studio 2022, link freeglut.lib + opengl32.lib + glu32.lib
//                  OR: g++ main.cpp -o factory.exe -lfreeglut -lopengl32 -lglu32
// Build (macOS):   g++ main.cpp -o factory -framework OpenGL -framework GLUT -Wno-deprecated
// Build (Linux):   g++ main.cpp -o factory -lGL -lGLU -lglut

// ============================================================================
// Platform-safe headers
// ============================================================================
#ifdef __APPLE__
  #include <GLUT/glut.h>
#else
  #include <GL/glut.h>
#endif
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ============================================================================
// CONSTANTS — global scope, no magic numbers anywhere below
// ============================================================================
const float SCENE_DURATION     = 120.0f;   // total loop length in seconds
const float STAGE_CONVEYOR_END =  20.0f;   // end of conveyor-in stage
const float STAGE_PICKUP_END   =  45.0f;   // end of pick-up stage
const float STAGE_PLACE_END    =  70.0f;   // end of rotate-and-place stage
const float STAGE_WELD_END     =  95.0f;   // end of welding stage
const float STAGE_SCAN_END     = 110.0f;   // end of quality-scan stage

const float BELT1_START_X = -8.0f;         // conveyor 1 left edge
const float BELT1_END_X   = -1.5f;         // conveyor 1 right edge (arm reach: ~1.8 units)
const float BELT2_START_X =  3.5f;         // conveyor 2 left edge (pushed further right for a gentler ramp slope)
const float BELT2_END_X   =  9.0f;         // conveyor 2 right edge (exit)
const float BELT_Y        = -0.2f;         // belt surface Y
const float WELD_X        =  1.5f;         // welding terminal X (arm max reach ~1.8)
// Weld terminal body centred at Y=0.5, size 1.0 → top face at Y=1.0.
// Box (PART_SIZE=0.5) must sit ON TOP → box centre at Y = 1.0 + 0.25 = 1.25
const float WELD_Y        =  1.25f;        // box centre Y when resting on weld platform
const float PART_SIZE     =  0.5f;         // box cube half-extent (full side = 0.5)
const float PART_DEPTH    =  0.35f;        // box Z extent (narrower so claws straddle it)
// Belt geometry note:
//   Rollers: centre Y = BELT_Y = -0.2, radius = 0.2 → roller TOPS at Y = 0.0
//   Belt surface drawn at Y = 0.0 (matches roller tops)
//   Box bottom on belt = 0.0 → box centre = PART_SIZE*0.5 = 0.25
const float BELT_SURFACE_Y = 0.0f;         // belt/roller top surface Y

// Mutable globals (only these + gScene + gLastTime)
int windowW = 1280;
int windowH = 720;

// ============================================================================
// UTILITY FUNCTIONS — free functions used by all classes
// ============================================================================

// Clamp-interpolate sceneTime into [0,1] over a time range
float stageT(float sceneTime, float start, float end) {
    float t = (sceneTime - start) / (end - start);
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

// Linear interpolation
float lerpF(float a, float b, float t) {
    return a + (b - a) * t;
}

// Random float in [mn, mx]
float randF(float mn, float mx) {
    return mn + (mx - mn) * (rand() / (float)RAND_MAX);
}

// Forward-declare the shared drawBox — implemented after all classes
void drawBox(float w, float h, float d);
void drawTexturedBox(float w, float h, float d, float uOff = 0.0f);

// ============================================================================
// CLASS: Timeline
// Owns all time and stage-machine logic. Every other class reads sceneTime
// and the current stage through a const Timeline& reference.
// ============================================================================
class Timeline {
public:
    enum Stage {
        CONVEYOR_IN,     // 0s  – 20s
        PICKUP,          // 20s – 45s
        ROTATE_PLACE,    // 45s – 70s
        WELDING,         // 70s – 95s
        SCAN,            // 95s – 110s
        EXIT             // 110s– 120s
    };

    Timeline() : sceneTime(0.0f), currentStage(CONVEYOR_IN) {}

    // Advance clock by deltaTime; loop at SCENE_DURATION
    void update(float dt) {
        sceneTime += dt;
        if (sceneTime >= SCENE_DURATION) sceneTime = 0.0f;
        updateStage();
    }

    float getTime()  const { return sceneTime;    }
    Stage getStage() const { return currentStage;  }

    // Convenience: clamp-interpolate sceneTime within [start,end] -> [0,1]
    float stageProgress(float start, float end) const {
        return stageT(sceneTime, start, end);
    }

    // Human-readable label for the HUD
    const char* getStageName() const {
        switch (currentStage) {
            case CONVEYOR_IN:  return "Stage 1: Conveyor In";
            case PICKUP:       return "Stage 2: Pick Up";
            case ROTATE_PLACE: return "Stage 3: Rotate & Place";
            case WELDING:      return "Stage 4: Welding";
            case SCAN:         return "Stage 5: Quality Scan";
            case EXIT:         return "Stage 6: Exit";
            default:           return "";
        }
    }

private:
    float sceneTime;
    Stage currentStage;

    void updateStage() {
        if      (sceneTime < STAGE_CONVEYOR_END) currentStage = CONVEYOR_IN;
        else if (sceneTime < STAGE_PICKUP_END)   currentStage = PICKUP;
        else if (sceneTime < STAGE_PLACE_END)    currentStage = ROTATE_PLACE;
        else if (sceneTime < STAGE_WELD_END)     currentStage = WELDING;
        else if (sceneTime < STAGE_SCAN_END)     currentStage = SCAN;
        else                                     currentStage = EXIT;
    }
};

// ============================================================================
// CLASS: TextureManager
// Procedurally generates all four textures at startup (no external files).
// Provides bind/unbind helpers used by every drawing routine.
// ============================================================================
class TextureManager {
public:
    enum TexID { CONVEYOR, UNWELDED_PART, WELDED_PART, FLOOR, TEX_COUNT };

    TextureManager() {
        for (int i = 0; i < TEX_COUNT; ++i) textures[i] = 0;
    }

    // Generate and upload all textures — call once after GL context exists
    void init() {
        makeConveyorTex();
        makeRawPartTex();
        makeWeldedPartTex();
        makeFloorTex();
    }

    void bind(TexID id) const {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, textures[id]);
    }

    void unbind() const {
        glDisable(GL_TEXTURE_2D);
    }

private:
    GLuint textures[TEX_COUNT];

    // Upload raw RGB pixel data to a new GL texture object
    void uploadTexture(int slot, int w, int h,
                       unsigned char* data, GLint wrap) {
        glGenTextures(1, &textures[slot]);
        glBindTexture(GL_TEXTURE_2D, textures[slot]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0,
                     GL_RGB, GL_UNSIGNED_BYTE, data);
    }

    // Alternating dark-grey / black horizontal stripes (2px each)
    void makeConveyorTex() {
        const int SZ = 16;
        unsigned char data[SZ * SZ * 3];
        for (int y = 0; y < SZ; ++y) {
            // 2-pixel-wide stripes: rows 0-1 dark grey, 2-3 black, etc.
            bool dark = ((y / 2) % 2 == 0);
            unsigned char v = dark ? 40 : 10;
            for (int x = 0; x < SZ; ++x) {
                int i = (y * SZ + x) * 3;
                data[i] = data[i + 1] = data[i + 2] = v;
            }
        }
        uploadTexture(CONVEYOR, SZ, SZ, data, GL_REPEAT);
    }

    // Grey noise — fixed seed for determinism
    void makeRawPartTex() {
        const int SZ = 16;
        unsigned char data[SZ * SZ * 3];
        srand(42);
        for (int y = 0; y < SZ; ++y) {
            for (int x = 0; x < SZ; ++x) {
                int i = (y * SZ + x) * 3;
                data[i    ] = (unsigned char)(100 + rand() % 40);
                data[i + 1] = (unsigned char)(100 + rand() % 40);
                data[i + 2] = (unsigned char)(105 + rand() % 40);
            }
        }
        uploadTexture(UNWELDED_PART, SZ, SZ, data, GL_CLAMP);
    }

    // Polished metal with a highlight band on rows 6-9
    void makeWeldedPartTex() {
        const int SZ = 16;
        unsigned char data[SZ * SZ * 3];
        for (int y = 0; y < SZ; ++y) {
            bool highlight = (y >= 6 && y <= 9);
            for (int x = 0; x < SZ; ++x) {
                int i = (y * SZ + x) * 3;
                if (highlight) {
                    data[i] = 220; data[i + 1] = 225; data[i + 2] = 235;
                } else {
                    data[i] = 180; data[i + 1] = 185; data[i + 2] = 195;
                }
            }
        }
        uploadTexture(WELDED_PART, SZ, SZ, data, GL_CLAMP);
    }

    // Industrial checkerboard floor (4px tiles)
    void makeFloorTex() {
        const int SZ = 32;
        unsigned char data[SZ * SZ * 3];
        for (int y = 0; y < SZ; ++y) {
            for (int x = 0; x < SZ; ++x) {
                int i = (y * SZ + x) * 3;
                bool light = ((x / 4 + y / 4) % 2 == 0);
                if (light) {
                    data[i] = 160; data[i + 1] = 160; data[i + 2] = 165;
                } else {
                    data[i] = 130; data[i + 1] = 130; data[i + 2] = 135;
                }
            }
        }
        uploadTexture(FLOOR, SZ, SZ, data, GL_REPEAT);
    }
};

// ============================================================================
// CLASS: RoboticArm
// Hierarchical articulated arm: base → shoulder → upper arm → elbow →
// forearm → wrist → gripper.  All joint angles are pure functions of
// the Timeline, computed each frame in update().
//
// Coordinate convention (with baseRotY = 0):
//   Positive shoulderAngle around Z tilts the arm toward -X (belt-1 side).
//   ROTATE_PLACE sweeps baseRotY from 0 → 180 to carry the part from the
//   belt-1 side all the way around to the weld-terminal side (+X).
// ============================================================================
class RoboticArm {
public:
    RoboticArm()
        : baseRotY(0.0f), shoulderAngle(30.0f),
          elbowAngle(45.0f), gripperAngle(25.0f) {}

    // Compute all joint angles from the current stage & time.
    // All poses are FK-verified against the scene geometry:
    //   Arm at origin, BELT1_END_X=-1.5, WELD_X=1.5, box Y=0.25, weld Y=1.0
    void update(const Timeline& tl) {
        // Home: resting pose, arm angled toward belt-1 side
        const float homeBaseY   =   0.0f;
        const float homeShould  =  30.0f;
        const float homeElbow   =  45.0f;  // tip ≈ (-1.27, 1.57)
        const float homeGrip    =  25.0f;

        // Grab: FK-verified → tip = (-1.501, 0.250) — exactly at box centre on belt
        const float grabShould  =  71.0f;
        const float grabElbow   =  65.0f;

        // Lift: FK-verified → tip = (-1.346, 1.526) — high clearance during 180° swing
        const float liftShould  =  35.0f;
        const float liftElbow   =  40.0f;

        // Place: analytically solved for wrist at (lx=-1.5, ly=1.25) with base=180°.
        // Derivation (EA from law-of-cosines, SA from IK):
        //   c = dist(shoulder,(−1.5,0.75)) = 1.677
        //   cos(EA) = (1+0.64−1.677²)/1.6 = 0.733 → EA ≈ 42.8°
        //   SA ≈ 44.5° (elbow-down solution)
        // Verification: lx=−sin44.5−0.8·sin87.3=−1.501, ly=0.5+cos44.5+0.8·cos87.3=1.252 ✓
        const float placeShould =  44.5f;
        const float placeElbow  =  43.0f;

        switch (tl.getStage()) {
            // ── Stage 1: idle at home while box rides belt ──────────────────
            case Timeline::CONVEYOR_IN:
                baseRotY      = homeBaseY;
                shoulderAngle = homeShould;
                elbowAngle    = homeElbow;
                gripperAngle  = homeGrip;
                break;

            // ── Stage 2: reach → grip → lift ────────────────────────────────
            case Timeline::PICKUP: {
                //   0.00–0.40 : arm moves from home to grab pose, gripper opens
                //   0.40–0.60 : arm holds at grab pose, gripper closes on box
                //   0.60–1.00 : arm lifts box from belt to lift pose
                float tp = tl.stageProgress(20.0f, 45.0f);
                baseRotY = homeBaseY;

                if (tp < 0.40f) {
                    float t1 = tp / 0.40f;
                    shoulderAngle = lerpF(homeShould, grabShould, t1);
                    elbowAngle    = lerpF(homeElbow,  grabElbow,  t1);
                    gripperAngle  = lerpF(homeGrip,   40.0f,      t1);
                } else if (tp < 0.60f) {
                    float t2 = (tp - 0.40f) / 0.20f;
                    shoulderAngle = grabShould;
                    elbowAngle    = grabElbow;
                    gripperAngle  = lerpF(40.0f, 3.0f, t2);  // close on box
                } else {
                    float t3 = (tp - 0.60f) / 0.40f;
                    shoulderAngle = lerpF(grabShould, liftShould, t3);
                    elbowAngle    = lerpF(grabElbow,  liftElbow,  t3);
                    gripperAngle  = 3.0f;  // gripped
                }
                break;
            }

            // ── Stage 3: swing → lower → release ───────────────────────────
            case Timeline::ROTATE_PLACE: {
                //   0.00–0.60 : base sweeps 0→180°, arm at lift pose
                //   0.60–0.85 : arm lowers from lift to place pose over weld
                //   0.85–1.00 : gripper opens, releases box on platform
                float tp = tl.stageProgress(45.0f, 70.0f);

                if (tp < 0.60f) {
                    float t1 = tp / 0.60f;
                    baseRotY      = lerpF(0.0f, 180.0f, t1);
                    shoulderAngle = liftShould;
                    elbowAngle    = liftElbow;
                    gripperAngle  = 3.0f;
                } else if (tp < 0.85f) {
                    float t2 = (tp - 0.60f) / 0.25f;
                    baseRotY      = 180.0f;
                    shoulderAngle = lerpF(liftShould, placeShould, t2);
                    elbowAngle    = lerpF(liftElbow,  placeElbow,  t2);
                    gripperAngle  = 3.0f;
                } else {
                    float t3 = (tp - 0.85f) / 0.15f;
                    baseRotY      = 180.0f;
                    shoulderAngle = placeShould;
                    elbowAngle    = placeElbow;
                    gripperAngle  = lerpF(3.0f, 30.0f, t3);  // open wide
                }
                break;
            }

            // ── Stage 4: arm retracts UP, then swings REVERSE to home, welding runs
            case Timeline::WELDING: {
                float tp = tl.stageProgress(70.0f, 95.0f);
                if (tp < 0.10f) {
                    float t1 = tp / 0.10f;
                    // 1. Move up first to avoid hitting the platform
                    baseRotY      = 180.0f;
                    shoulderAngle = lerpF(placeShould, liftShould, t1);
                    elbowAngle    = lerpF(placeElbow,  liftElbow,  t1);
                    gripperAngle  = lerpF(30.0f,       homeGrip,   t1);
                } else if (tp < 0.25f) {
                    float t2 = (tp - 0.10f) / 0.15f;
                    // 2. Swing base back in reverse (180 -> 0)
                    baseRotY      = lerpF(180.0f, 0.0f, t2);
                    shoulderAngle = liftShould;
                    elbowAngle    = liftElbow;
                    gripperAngle  = homeGrip;
                } else if (tp < 0.35f) {
                    float t3 = (tp - 0.25f) / 0.10f;
                    // 3. Settle to home pose
                    baseRotY      = 0.0f;
                    shoulderAngle = lerpF(liftShould, homeShould, t3);
                    elbowAngle    = lerpF(liftElbow,  homeElbow,  t3);
                    gripperAngle  = homeGrip;
                } else {
                    baseRotY      = 0.0f;
                    shoulderAngle = homeShould;
                    elbowAngle    = homeElbow;
                    gripperAngle  = homeGrip;
                }
                break;
            }

            // ── Stage 5 & 6: arm remains idle at home ───────────────────────
            case Timeline::SCAN:
            case Timeline::EXIT: {
                baseRotY      = 0.0f;
                shoulderAngle = homeShould;
                elbowAngle    = homeElbow;
                gripperAngle  = homeGrip;
                break;
            }
        }
    }

    // Forward kinematics: compute the gripper-tip world position.
    // Uses the same chain lengths as the draw() hierarchy so that the
    // part cube can be parented to the gripper during grab phases.
    //
    // Chain (all in the arm's local frame before Y rotation):
    //   shoulder offset : (0, 0.5, 0)
    //   upper arm reach : 1.0 along R_Z(shoulderAngle) * Y
    //   forearm  reach  : 0.8 along R_Z(shoulderAngle+elbowAngle) * Y
    //
    // Then apply the base Y rotation to yield world coords.
    void getGripperTip(float& wx, float& wy, float& wz) const {
        float SA = shoulderAngle * (float)(M_PI / 180.0);
        float EA = elbowAngle    * (float)(M_PI / 180.0);
        float BY = baseRotY      * (float)(M_PI / 180.0);

        // Wrist position in the pre-base-rotation (arm-local) frame.
        // R_Z(angle)*(0,1,0) = (-sin(angle), cos(angle), 0)
        float lx = -sinf(SA) - 0.8f * sinf(SA + EA);
        float ly =  0.5f + cosf(SA) + 0.8f * cosf(SA + EA);

        // Apply base Y rotation (standard column-major OpenGL convention)
        wx =  lx * cosf(BY);
        wy =  ly;
        wz = -lx * sinf(BY);
    }

    // Render the arm with hierarchical push/pop transforms
    void draw() const {
        glColor3f(0.55f, 0.55f, 0.6f);

        glPushMatrix();                               // ARM ROOT
            glRotatef(baseRotY, 0.0f, 1.0f, 0.0f);
            drawBase();

            glPushMatrix();                           // SHOULDER
                glTranslatef(0.0f, 0.5f, 0.0f);
                glRotatef(shoulderAngle, 0.0f, 0.0f, 1.0f);
                drawUpperArm();

                glPushMatrix();                       // ELBOW
                    glTranslatef(0.0f, 1.0f, 0.0f);
                    glRotatef(elbowAngle, 0.0f, 0.0f, 1.0f);
                    drawForearm();

                    glPushMatrix();                   // WRIST + GRIPPER
                        glTranslatef(0.0f, 0.8f, 0.0f);
                        drawGripper();
                    glPopMatrix();
                glPopMatrix();
            glPopMatrix();
        glPopMatrix();
    }

private:
    float baseRotY;
    float shoulderAngle;
    float elbowAngle;
    float gripperAngle;

    // Draw a cylinder at the origin extending upward along Y
    void drawCylinder(float radius, float height) const {
        const int SLICES = 24;
        const float step = (float)(2.0 * M_PI / SLICES);

        // Bottom cap
        glBegin(GL_TRIANGLE_FAN);
            glNormal3f(0.0f, -1.0f, 0.0f);
            glVertex3f(0.0f, 0.0f, 0.0f);
            for (int i = SLICES; i >= 0; --i) {
                float a = i * step;
                glVertex3f(cosf(a) * radius, 0.0f, sinf(a) * radius);
            }
        glEnd();

        // Top cap
        glBegin(GL_TRIANGLE_FAN);
            glNormal3f(0.0f, 1.0f, 0.0f);
            glVertex3f(0.0f, height, 0.0f);
            for (int i = 0; i <= SLICES; ++i) {
                float a = i * step;
                glVertex3f(cosf(a) * radius, height, sinf(a) * radius);
            }
        glEnd();

        // Side wall
        glBegin(GL_QUAD_STRIP);
            for (int i = 0; i <= SLICES; ++i) {
                float a = i * step;
                float nx = cosf(a), nz = sinf(a);
                glNormal3f(nx, 0.0f, nz);
                glVertex3f(nx * radius, 0.0f,   nz * radius);
                glVertex3f(nx * radius, height, nz * radius);
            }
        glEnd();
    }

    void drawBase() const {
        glColor3f(0.45f, 0.45f, 0.5f);
        drawCylinder(0.3f, 0.5f);
    }

    void drawUpperArm() const {
        glColor3f(0.55f, 0.55f, 0.6f);
        glPushMatrix();
            glTranslatef(0.0f, 0.5f, 0.0f);
            drawBox(0.16f, 1.0f, 0.16f);  // narrower in Z to stay clear of box
        glPopMatrix();
    }

    void drawForearm() const {
        glColor3f(0.5f, 0.5f, 0.55f);
        glPushMatrix();
            glTranslatef(0.0f, 0.4f, 0.0f);
            drawBox(0.12f, 0.8f, 0.12f);  // narrower in Z
        glPopMatrix();
    }

    void drawGripper() const {
        glColor3f(0.6f, 0.6f, 0.65f);

        // Wrist block — narrowed in Z to stay clear of box
        drawBox(0.12f, 0.12f, 0.20f);

        // Claws open/close in Z to straddle the box.
        // Box PART_DEPTH=0.35 → half=0.175.  Claws at z=±0.22 are OUTSIDE the box.
        // Each claw rotates around local X about a pivot at z=±0.22,
        // then the claw body hangs 0.18 below that pivot.
        glColor3f(0.55f, 0.55f, 0.62f);
        // Left claw
        glPushMatrix();
            glTranslatef(0.0f, -0.06f,  0.22f);      // pivot at z=+0.22
            glRotatef( gripperAngle, 1.0f, 0.0f, 0.0f);
            glTranslatef(0.0f, -0.18f, 0.0f);         // claw centre below pivot
            drawBox(0.09f, 0.36f, 0.07f);
        glPopMatrix();
        // Right claw
        glPushMatrix();
            glTranslatef(0.0f, -0.06f, -0.22f);      // pivot at z=-0.22
            glRotatef(-gripperAngle, 1.0f, 0.0f, 0.0f);
            glTranslatef(0.0f, -0.18f, 0.0f);
            drawBox(0.09f, 0.36f, 0.07f);
        glPopMatrix();
    }
};

// ============================================================================
// CLASS: ConveyorSystem
// Manages both conveyor belts, the animated part (cube), and the camera.
// Part position is a pure function of Timeline — no drift.
// ============================================================================
class ConveyorSystem {
public:
    ConveyorSystem()
        : rollerAngle(0.0f), beltUOffset(0.0f),
          partX(BELT1_START_X + 1.0f),
          // beltPartY: belt top = BELT_Y+0.05 = -0.15, box half = 0.25, centre = 0.10
          partY(BELT_Y + 0.05f + PART_SIZE * 0.5f),
          partZ(0.0f),
          gripperTipX(0.0f), gripperTipY(0.0f), gripperTipZ(0.0f)
    {
        // Wide default camera to see both belts and the arm
        camDefault.ex = -1.0f; camDefault.ey = 6.0f;  camDefault.ez = 13.0f;
        camDefault.cx =  0.5f; camDefault.cy = 1.0f;  camDefault.cz =  0.0f;

        // Close-up on the weld/scan area
        camWeld.ex = 3.0f;  camWeld.ey = 3.5f;  camWeld.ez = 7.0f;
        camWeld.cx = 1.5f;  camWeld.cy = 1.0f;  camWeld.cz = 0.0f;

        camCurrent = camDefault;
    }

    // Called by Scene after arm.getGripperTip() so part can track the gripper
    void setGripperTip(float x, float y, float z) {
        gripperTipX = x;
        gripperTipY = y;
        gripperTipZ = z;
    }

    // Update rollers, belt scroll, part position, camera — every frame
    void update(const Timeline& tl, float dt) {
        rollerAngle += 120.0f * dt;
        beltUOffset += 0.3f * dt;
        if (beltUOffset > 1.0f) beltUOffset -= 1.0f;  // prevent overflow

        updatePartPosition(tl);
        updateCamera(tl);
    }

    // Draw conveyor belt 1 (negative-X side)
    void drawBelt1(const TextureManager& tex) const {
        drawBeltGeometry(BELT1_START_X, BELT1_END_X, tex);
        // Rollers spaced evenly; last one exactly at BELT1_END_X
        float positions[4] = { -7.0f, -5.0f, -3.0f, BELT1_END_X };
        drawRollers(positions, 4);
    }

    // Draw conveyor belt 2 (positive-X side)
    void drawBelt2(const TextureManager& tex) const {
        drawBeltGeometry(BELT2_START_X, BELT2_END_X, tex);
        // Rollers: start at BELT2_START_X, then evenly spaced
        float positions[4] = { BELT2_START_X, BELT2_START_X + 1.5f, BELT2_START_X + 3.0f, BELT2_START_X + 4.5f };
        drawRollers(positions, 4);
    }

    void drawPart(const Timeline& tl, const TextureManager& tex) const {
        if (tl.getTime() < STAGE_WELD_END)
            tex.bind(TextureManager::UNWELDED_PART);
        else
            tex.bind(TextureManager::WELDED_PART);

        GLfloat amb[]  = { 0.2f, 0.2f, 0.25f, 1.0f };
        GLfloat diff[] = { 0.5f, 0.5f, 0.6f,  1.0f };
        GLfloat spec[] = { 0.9f, 0.9f, 1.0f,  1.0f };
        GLfloat shin[] = { 64.0f };
        glMaterialfv(GL_FRONT, GL_AMBIENT,   amb);
        glMaterialfv(GL_FRONT, GL_DIFFUSE,   diff);
        glMaterialfv(GL_FRONT, GL_SPECULAR,  spec);
        glMaterialfv(GL_FRONT, GL_SHININESS, shin);

        glColor3f(0.6f, 0.6f, 0.65f);
        glPushMatrix();
            glTranslatef(partX, partY, partZ);
            glRotatef(partPitch, 0.0f, 0.0f, 1.0f);
            // PART_SIZE × PART_SIZE × PART_DEPTH  (narrower in Z than X/Y)
            drawTexturedBox(PART_SIZE, PART_SIZE, PART_DEPTH, 0.0f);
        glPopMatrix();

        tex.unbind();
        GLfloat defAmb[]  = { 0.2f, 0.2f, 0.2f, 1.0f };
        GLfloat defDiff[] = { 0.8f, 0.8f, 0.8f, 1.0f };
        GLfloat defSpec[] = { 0.0f, 0.0f, 0.0f, 1.0f };
        GLfloat defShin[] = { 0.0f };
        glMaterialfv(GL_FRONT, GL_AMBIENT,   defAmb);
        glMaterialfv(GL_FRONT, GL_DIFFUSE,   defDiff);
        glMaterialfv(GL_FRONT, GL_SPECULAR,  defSpec);
        glMaterialfv(GL_FRONT, GL_SHININESS, defShin);
    }

    // Apply camera via gluLookAt — call once per frame before drawing
    void setupCamera() const {
        gluLookAt(camCurrent.ex, camCurrent.ey, camCurrent.ez,
                  camCurrent.cx, camCurrent.cy, camCurrent.cz,
                  0.0, 1.0, 0.0);
    }

    float getPartX() const { return partX; }
    float getPartY() const { return partY; }
    float getPartZ() const { return partZ; }

private:
    float rollerAngle;
    float beltUOffset;
    float partX, partY, partZ, partPitch;
    float gripperTipX, gripperTipY, gripperTipZ; // set by Scene each frame

    struct CamPos { float ex, ey, ez, cx, cy, cz; };
    CamPos camCurrent;
    CamPos camDefault;
    CamPos camWeld;

    // ---- Part position: follows gripper when grabbed, belt otherwise ----
    void updatePartPosition(const Timeline& tl) {
        // Belt surface is at BELT_SURFACE_Y = 0.0 (= roller tops).
        // Box half-height = PART_SIZE*0.5 = 0.25.
        // Box centre when resting on belt = 0.0 + 0.25 = 0.25.
        const float beltPartY = BELT_SURFACE_Y + PART_SIZE * 0.5f;   // = 0.25

        switch (tl.getStage()) {
            // ── Stage 1: riding belt-1 toward the arm ──────────────────────
            case Timeline::CONVEYOR_IN:
                partX = lerpF(BELT1_START_X + 1.0f, BELT1_END_X,
                              tl.stageProgress(0.0f, 20.0f));
                partY = beltPartY;
                partZ = 0.0f;
                partPitch = 0.0f;
                break;

            // ── Stage 2: arm reaches → grips → lifts ───────────────────────
            // Grab pose FK: wrist at (-1.501, 0.250) = exactly the box centre on belt.
            // Box stays on belt until tp=0.60 (gripper closed), then tracks wrist.
            // No Y offset needed: wrist IS at box centre when it closes.
            case Timeline::PICKUP: {
                float tp = tl.stageProgress(20.0f, 45.0f);
                if (tp < 0.60f) {
                    // Box on belt, arm reaching toward it
                    partX = BELT1_END_X;
                    partY = beltPartY;
                    partZ = 0.0f;
                    partPitch = 0.0f;
                } else {
                    // Gripper closed — box centre tracks wrist position
                    partX = gripperTipX;
                    partY = gripperTipY;
                    partZ = gripperTipZ;
                    partPitch = 0.0f;
                }
                break;
            }

            // ── Stage 3: arm swings 0→180°, lowers, releases ────────────────
            case Timeline::ROTATE_PLACE: {
                float tp = tl.stageProgress(45.0f, 70.0f);
                if (tp < 0.85f) {
                    // Box tracks wrist throughout swing + lower
                    partX = gripperTipX;
                    partY = gripperTipY;
                    partZ = gripperTipZ;
                } else {
                    // Gripper opens: box settles onto weld platform.
                    // Release starts from wherever the wrist is at tp=0.85.
                    float t3 = (tp - 0.85f) / 0.15f;
                    partX = lerpF(gripperTipX, WELD_X,  t3);
                    partY = lerpF(gripperTipY, WELD_Y,  t3);
                    partZ = lerpF(gripperTipZ, 0.0f,    t3);
                    partPitch = 0.0f;
                }
                break;
            }

            // ── Stage 4 & 5: box sits on weld platform ─────────────────────
            // WELD_Y=1.25: platform top=1.0, box bottom=1.0, box centre=1.25 ✓
            case Timeline::WELDING:
            case Timeline::SCAN:
                partX = WELD_X;
                partY = WELD_Y;
                partZ = 0.0f;
                partPitch = 0.0f;
                break;

            // ── Stage 6: finished box slides off platform, down ramp, onto belt-2 ─
            // Phase A (0–15%): Horizontal push from WELD_X to platform edge (X=2.0)
            // Phase B (15–30%): Slide diagonally down the ramp to Belt 2
            // Phase C (30–100%): Ride belt-2 to exit.
            case Timeline::EXIT: {
                float tp = tl.stageProgress(110.0f, 120.0f);
                if (tp < 0.15f) {
                    float td = tp / 0.15f;
                    partX = lerpF(WELD_X, 2.0f, td);
                    partY = WELD_Y;
                    partZ = 0.0f;
                    partPitch = 0.0f;
                } else if (tp < 0.30f) {
                    float td = (tp - 0.15f) / 0.15f;
                    partX = lerpF(2.0f, BELT2_START_X, td);
                    
                    // True angle of the ramp surface (from Y=1.0 to Y=0.0)
                    float rampAngle = atan2(0.0f - 1.0f, BELT2_START_X - 2.0f);
                    float rampAngleDeg = rampAngle * 180.0f / M_PI;
                    
                    // Smoothly tilt the box to match the slope, then flatten it as it lands
                    if (td < 0.2f) partPitch = lerpF(0.0f, rampAngleDeg, td / 0.2f);
                    else if (td > 0.8f) partPitch = lerpF(rampAngleDeg, 0.0f, (td - 0.8f) / 0.2f);
                    else partPitch = rampAngleDeg;

                    // Calculate perfect Y offset so the bottom flat face of the tilted box exactly touches the ramp
                    float pitchRad = partPitch * M_PI / 180.0f;
                    float yOffset = (PART_SIZE / 2.0f) / cosf(fabs(pitchRad));
                    
                    float rampY = lerpF(1.0f, 0.0f, td); // Surface Y of the ramp at current X
                    partY = rampY + yOffset;
                    partZ = 0.0f;
                } else {
                    float tb = (tp - 0.30f) / 0.70f;
                    partX = lerpF(BELT2_START_X, BELT2_END_X - 1.0f, tb);
                    partY = beltPartY;
                    partZ = 0.0f;
                    partPitch = 0.0f;
                }
                break;
            }
        }
    }

    // ---- Camera: blend between default wide view and weld/scan close-up ----
    // Blends in during WELDING and back out during SCAN/EXIT for a cinematic feel.
    void updateCamera(const Timeline& tl) {
        float t = tl.getTime();
        float blend;

        if (t < 65.0f) {
            blend = 0.0f;                                          // default view
        } else if (t < 75.0f) {
            blend = tl.stageProgress(65.0f, 75.0f);               // zoom in
        } else if (t < 100.0f) {
            blend = 1.0f;                                          // close-up
        } else if (t < 110.0f) {
            blend = lerpF(1.0f, 0.0f, tl.stageProgress(100.0f, 110.0f)); // zoom out
        } else {
            blend = 0.0f;                                          // default for exit
        }

        camCurrent.ex = lerpF(camDefault.ex, camWeld.ex, blend);
        camCurrent.ey = lerpF(camDefault.ey, camWeld.ey, blend);
        camCurrent.ez = lerpF(camDefault.ez, camWeld.ez, blend);
        camCurrent.cx = lerpF(camDefault.cx, camWeld.cx, blend);
        camCurrent.cy = lerpF(camDefault.cy, camWeld.cy, blend);
        camCurrent.cz = lerpF(camDefault.cz, camWeld.cz, blend);
    }

    // ---- Draw belt surface — top face at BELT_SURFACE_Y=0 (= roller tops) ----
    void drawBeltGeometry(float x0, float x1,
                          const TextureManager& tex) const {
        tex.bind(TextureManager::CONVEYOR);
        glColor3f(0.32f, 0.32f, 0.35f);

        // Belt top surface at BELT_SURFACE_Y = 0.0 (consistent with roller tops)
        // Belt slab goes down to BELT_Y - 0.2 = -0.4 (thick enough to look solid)
        float y1 = BELT_SURFACE_Y;          // = 0.0 — top visible face
        float y0_slab = BELT_Y - 0.2f;     // = -0.4 — bottom of slab
        float z0 = -1.0f, z1 = 1.0f;

        // Top face
        glBegin(GL_QUADS);
            glNormal3f(0.0f, 1.0f, 0.0f);
            glTexCoord2f(0.0f + beltUOffset, 0.0f); glVertex3f(x0, y1, z0);
            glTexCoord2f(3.0f + beltUOffset, 0.0f); glVertex3f(x1, y1, z0);
            glTexCoord2f(3.0f + beltUOffset, 1.0f); glVertex3f(x1, y1, z1);
            glTexCoord2f(0.0f + beltUOffset, 1.0f); glVertex3f(x0, y1, z1);
        glEnd();

        // Front face (+Z)
        glBegin(GL_QUADS);
            glNormal3f(0.0f, 0.0f, 1.0f);
            glTexCoord2f(0.0f, 0.0f); glVertex3f(x0, y0_slab, z1);
            glTexCoord2f(3.0f, 0.0f); glVertex3f(x1, y0_slab, z1);
            glTexCoord2f(3.0f, 1.0f); glVertex3f(x1, y1,      z1);
            glTexCoord2f(0.0f, 1.0f); glVertex3f(x0, y1,      z1);
        glEnd();

        // Back face (-Z)
        glBegin(GL_QUADS);
            glNormal3f(0.0f, 0.0f, -1.0f);
            glTexCoord2f(0.0f, 0.0f); glVertex3f(x1, y0_slab, z0);
            glTexCoord2f(3.0f, 0.0f); glVertex3f(x0, y0_slab, z0);
            glTexCoord2f(3.0f, 1.0f); glVertex3f(x0, y1,      z0);
            glTexCoord2f(0.0f, 1.0f); glVertex3f(x1, y1,      z0);
        glEnd();

        tex.unbind();

        // Side frame rails
        glColor3f(0.28f, 0.28f, 0.30f);
        float midX = (x0 + x1) * 0.5f;
        float lenX = x1 - x0;
        glPushMatrix();
            glTranslatef(midX, BELT_Y - 0.1f, z1 + 0.08f);
            drawBox(lenX, 0.25f, 0.06f);
        glPopMatrix();
        glPushMatrix();
            glTranslatef(midX, BELT_Y - 0.1f, z0 - 0.08f);
            drawBox(lenX, 0.25f, 0.06f);
        glPopMatrix();
    }

    // ---- Draw cylindrical rollers at given X positions ----
    void drawRollers(const float* xPositions, int count) const {
        glColor3f(0.4f, 0.4f, 0.42f);
        const int SLICES = 16;
        const float step = (float)(2.0 * M_PI / SLICES);
        const float radius = 0.2f;
        const float z0 = -1.0f, z1 = 1.0f;

        for (int r = 0; r < count; ++r) {
            float xp = xPositions[r];
            glPushMatrix();
                glTranslatef(xp, BELT_Y, 0.0f);
                glRotatef(rollerAngle, 0.0f, 0.0f, 1.0f);

                // Cylinder along Z axis from z0 to z1
                glBegin(GL_QUAD_STRIP);
                    for (int i = 0; i <= SLICES; ++i) {
                        float a = i * step;
                        float nx = cosf(a), ny = sinf(a);
                        glNormal3f(nx, ny, 0.0f);
                        glVertex3f(nx * radius, ny * radius, z0);
                        glVertex3f(nx * radius, ny * radius, z1);
                    }
                glEnd();

                // End caps
                glBegin(GL_TRIANGLE_FAN);
                    glNormal3f(0.0f, 0.0f, -1.0f);
                    glVertex3f(0.0f, 0.0f, z0);
                    for (int i = SLICES; i >= 0; --i) {
                        float a = i * step;
                        glVertex3f(cosf(a) * radius, sinf(a) * radius, z0);
                    }
                glEnd();
                glBegin(GL_TRIANGLE_FAN);
                    glNormal3f(0.0f, 0.0f, 1.0f);
                    glVertex3f(0.0f, 0.0f, z1);
                    for (int i = 0; i <= SLICES; ++i) {
                        float a = i * step;
                        glVertex3f(cosf(a) * radius, sinf(a) * radius, z1);
                    }
                glEnd();
            glPopMatrix();
        }
    }
};

// ============================================================================
// CLASS: LightingSystem
// Controls GL_LIGHT0 (ambient scene light, always on) and GL_LIGHT1
// (welding spotlight, active only during STAGE_WRAPPING).
// Also owns the scanner beam drawing.
// ============================================================================
class LightingSystem {
public:
    LightingSystem() : weldLightIntensity(0.0f), weldLightActive(false) {}

    // Call once after GL context is ready
    void init() {
        glEnable(GL_LIGHTING);
        glEnable(GL_LIGHT0);
        glEnable(GL_LIGHT2);
        glEnable(GL_LIGHT3);
        glEnable(GL_NORMALIZE);
        glEnable(GL_COLOR_MATERIAL);
        glColorMaterial(GL_FRONT, GL_AMBIENT_AND_DIFFUSE);
        weldLightIntensity = 0.0f;
        weldLightActive = false;
    }

    // Recompute weld-light state from timeline
    void update(const Timeline& tl) {
        float t = tl.getTime();
        weldLightActive    = (t >= STAGE_PLACE_END && t < STAGE_WELD_END);
        weldLightIntensity = tl.stageProgress(70.0f, 80.0f);
    }

    // Upload light parameters — call each frame after camera is set
    void setupLights() const {
        setLight0();
        setLight2();
        setLight3();
        if (weldLightActive) {
            glEnable(GL_LIGHT1);
            setLight1();
        } else {
            glDisable(GL_LIGHT1);
        }
    }

    // Draw the scanner gantry structure — ALWAYS present as factory infrastructure.
    // The laser beam only activates during SCAN stage.
    // This prevents the "appear from nowhere" problem.
    // Draw hanging factory lamp shades
    void drawOverheadLamps() const {
        // Factory lamps hanging from ceiling (ceiling Y ≈ 5.0)
        // Let's place two large industrial lamps overhead
        float lampPositions[2][3] = {
            { -3.0f, 4.0f, 0.0f },
            {  5.0f, 4.0f, 0.0f }
        };

        for (int i = 0; i < 2; ++i) {
            glPushMatrix();
                glTranslatef(lampPositions[i][0], lampPositions[i][1], lampPositions[i][2]);
                
                // Hanging wire
                glColor3f(0.2f, 0.2f, 0.25f);
                glPushMatrix();
                    glTranslatef(0.0f, 0.5f, 0.0f);
                    drawBox(0.02f, 1.0f, 0.02f);
                glPopMatrix();
                
                // Lamp shade (a cone or just a flattened box/pyramid)
                // Set explicitly to an industrial yellow/orange color so they match prominently
                glColor3f(0.9f, 0.6f, 0.2f); 
                glPushMatrix();
                    glTranslatef(0.0f, 0.0f, 0.0f);
                    drawBox(0.6f, 0.15f, 0.6f);
                glPopMatrix();

                // Glowing bulb inside
                GLfloat bulbEmis[] = { 1.0f, 0.95f, 0.8f, 1.0f };
                glMaterialfv(GL_FRONT, GL_EMISSION, bulbEmis);
                glColor3f(1.0f, 0.95f, 0.8f);
                glPushMatrix();
                    glTranslatef(0.0f, -0.05f, 0.0f);
                    drawBox(0.2f, 0.1f, 0.2f);
                glPopMatrix();
                
                GLfloat noEmis[] = { 0.0f, 0.0f, 0.0f, 1.0f };
                glMaterialfv(GL_FRONT, GL_EMISSION, noEmis);
            glPopMatrix();
        }

        // --- Volumetric Light Effect (Transparent Cone/Shaft) ---
        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT);
        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE); // Additive blending for the glow
        glDepthMask(GL_FALSE); // Do not write to depth buffer for transparent light shaft

        for (int i = 0; i < 2; ++i) {
            glPushMatrix();
                glTranslatef(lampPositions[i][0], lampPositions[i][1] - 0.05f, lampPositions[i][2]);
                
                // Downward expanding light shaft - made much more subtle
                float topR = 0.25f;
                float botR = 3.0f;
                float botY = -4.5f; // Reach down to the floor
                float alphaTop = 0.08f; // Softer, lighter effect
                float alphaBot = 0.0f;

                glBegin(GL_QUADS);
                    // Front face
                    glColor4f(1.0f, 0.9f, 0.6f, alphaTop); glVertex3f(-topR, 0.0f, topR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaTop); glVertex3f( topR, 0.0f, topR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaBot); glVertex3f( botR, botY, botR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaBot); glVertex3f(-botR, botY, botR);
                    
                    // Back face
                    glColor4f(1.0f, 0.9f, 0.6f, alphaTop); glVertex3f( topR, 0.0f, -topR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaTop); glVertex3f(-topR, 0.0f, -topR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaBot); glVertex3f(-botR, botY, -botR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaBot); glVertex3f( botR, botY, -botR);

                    // Left face
                    glColor4f(1.0f, 0.9f, 0.6f, alphaTop); glVertex3f(-topR, 0.0f, -topR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaTop); glVertex3f(-topR, 0.0f,  topR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaBot); glVertex3f(-botR, botY,  botR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaBot); glVertex3f(-botR, botY, -botR);

                    // Right face
                    glColor4f(1.0f, 0.9f, 0.6f, alphaTop); glVertex3f( topR, 0.0f,  topR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaTop); glVertex3f( topR, 0.0f, -topR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaBot); glVertex3f( botR, botY, -botR);
                    glColor4f(1.0f, 0.9f, 0.6f, alphaBot); glVertex3f( botR, botY,  botR);
                glEnd();
            glPopMatrix();
        }

        glPopAttrib(); // Restores depth mask, blending, and lighting
    }

    void drawScannerBeam(const Timeline& tl) const {
        // ─── Scanner gantry: permanent factory structure ───────────────────
        // The gantry straddles the welding terminal and is always visible.
        // Post bases are bolted into the floor; the scanner head parks at
        // the left end when idle and sweeps right-to-left during scanning.
        const float POST_L = WELD_X - 0.9f;   // left post X
        const float POST_R = WELD_X + 0.9f;   // right post X
        const float RAIL_Y = 2.8f;             // underside of top rail
        const float POST_H = RAIL_Y + 0.05f;   // centre Y of the post box

        // Determine scanner head X: parked left when idle, sweeps during scan
        float headX;
        bool scanning = (tl.getStage() == Timeline::SCAN);
        if (scanning) {
            float sp = tl.stageProgress(95.0f, 110.0f);
            // Smooth ease-in/ease-out using cosine.
            // 2 full cycles over the 15s scan duration (left -> right -> left -> right -> left)
            float pp = 0.5f - 0.5f * cosf(sp * 4.0f * (float)M_PI);
            headX = lerpF(POST_L + 0.05f, POST_R - 0.05f, pp);
        } else {
            headX = POST_L + 0.05f;  // parked at left when not scanning
        }

        // Left vertical post (moved to back to avoid belt collision)
        glColor3f(0.30f, 0.30f, 0.35f);
        glPushMatrix();
            glTranslatef(POST_L, POST_H, -0.7f);
            drawBox(0.09f, RAIL_Y * 2.0f + 0.1f, 0.09f);
        glPopMatrix();
        // Left horizontal support arm reaching forward
        glPushMatrix();
            glTranslatef(POST_L, RAIL_Y, -0.35f);
            drawBox(0.09f, 0.09f, 0.7f);
        glPopMatrix();

        // Right vertical post (moved to back to avoid belt collision)
        glPushMatrix();
            glTranslatef(POST_R, POST_H, -0.7f);
            drawBox(0.09f, RAIL_Y * 2.0f + 0.1f, 0.09f);
        glPopMatrix();
        // Right horizontal support arm reaching forward
        glPushMatrix();
            glTranslatef(POST_R, RAIL_Y, -0.35f);
            drawBox(0.09f, 0.09f, 0.7f);
        glPopMatrix();

        // Top rail connecting the two posts
        glColor3f(0.25f, 0.25f, 0.30f);
        glPushMatrix();
            glTranslatef(WELD_X, RAIL_Y + 0.06f, 0.0f);
            drawBox((POST_R - POST_L) + 0.09f, 0.12f, 0.14f);
        glPopMatrix();

        // Scanner head (slides along the top rail)
        glColor3f(0.20f, 0.20f, 0.25f);
        glPushMatrix();
            glTranslatef(headX, RAIL_Y - 0.04f, 0.0f);
            drawBox(0.22f, 0.18f, 0.18f);
        glPopMatrix();

        // Status LED on scanner head — green idle, red when scanning
        float ledR = scanning ? 1.0f : 0.0f;
        float ledG = scanning ? 0.0f : 1.0f;
        float ledPulse = scanning ? (0.5f + 0.5f * sinf(tl.getTime() * 10.0f)) : 0.4f;
        GLfloat ledEmis[] = { ledR * ledPulse * 0.8f,
                              ledG * ledPulse * 0.8f,
                              0.0f, 1.0f };
        glMaterialfv(GL_FRONT, GL_EMISSION, ledEmis);
        glColor3f(ledR * ledPulse, ledG * ledPulse, 0.0f);
        glPushMatrix();
            glTranslatef(headX, RAIL_Y - 0.04f, 0.095f);
            drawBox(0.05f, 0.05f, 0.02f);
        glPopMatrix();
        GLfloat noEmis[] = { 0.0f, 0.0f, 0.0f, 1.0f };
        glMaterialfv(GL_FRONT, GL_EMISSION, noEmis);

        // ─── Laser beam: only fires when scanner head is over the box ──────
        // Box is at WELD_X, with half-extent PART_SIZE/2 = 0.25.
        // We turn the laser on slightly before it hits the box and off slightly after.
        bool laserOn = scanning && (headX > WELD_X - 0.35f) && (headX < WELD_X + 0.35f);
        if (!laserOn) return;

        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);

        float beamTop = RAIL_Y - 0.13f;          // bottom face of scanner head
        float beamBot = WELD_Y + PART_SIZE * 0.5f; // top of the part

        // The laser is a line scanner, emitting a planar fan of light along the Z axis.
        // The fan originates from the head and spreads to +/- 0.3 in Z at the bottom.

        // Core beam fan
        glColor4f(1.0f, 0.05f, 0.05f, 0.60f);
        glBegin(GL_TRIANGLES);
            // Front face of the fan
            glVertex3f(headX, beamTop, 0.0f);
            glVertex3f(headX - 0.005f, beamBot, -0.3f);
            glVertex3f(headX - 0.005f, beamBot,  0.3f);

            // Back face of the fan
            glVertex3f(headX, beamTop, 0.0f);
            glVertex3f(headX + 0.005f, beamBot,  0.3f);
            glVertex3f(headX + 0.005f, beamBot, -0.3f);
        glEnd();

        // Outer glow fan
        glColor4f(1.0f, 0.15f, 0.1f, 0.20f);
        glBegin(GL_TRIANGLES);
            glVertex3f(headX, beamTop, 0.0f);
            glVertex3f(headX - 0.03f, beamBot, -0.35f);
            glVertex3f(headX - 0.03f, beamBot,  0.35f);

            glVertex3f(headX, beamTop, 0.0f);
            glVertex3f(headX + 0.03f, beamBot,  0.35f);
            glVertex3f(headX + 0.03f, beamBot, -0.35f);
        glEnd();

        // The bright laser line where the fan intersects the box surface
        float topY = WELD_Y + PART_SIZE * 0.5f + 0.002f;
        glColor4f(1.0f, 0.3f, 0.2f, 0.85f);
        glBegin(GL_QUADS);
            glVertex3f(headX - 0.015f, topY, -0.32f);
            glVertex3f(headX + 0.015f, topY, -0.32f);
            glVertex3f(headX + 0.015f, topY,  0.32f);
            glVertex3f(headX - 0.015f, topY,  0.32f);
        glEnd();

        // A slightly wider, softer glow line on the surface
        glColor4f(1.0f, 0.1f, 0.05f, 0.4f);
        glBegin(GL_QUADS);
            glVertex3f(headX - 0.04f, topY, -0.35f);
            glVertex3f(headX + 0.04f, topY, -0.35f);
            glVertex3f(headX + 0.04f, topY,  0.35f);
            glVertex3f(headX - 0.04f, topY,  0.35f);
        glEnd();

        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
    }

private:
    float weldLightIntensity;
    bool  weldLightActive;

    void setLight0() const {
        GLfloat pos[] = { 0.0f, 8.0f, 5.0f, 1.0f };
        GLfloat amb[] = { 0.3f, 0.3f, 0.3f, 1.0f };
        GLfloat dif[] = { 0.5f, 0.5f, 0.5f, 1.0f }; // reduced intensity since we added more lights
        GLfloat spc[] = { 0.3f, 0.3f, 0.3f, 1.0f };
        glLightfv(GL_LIGHT0, GL_POSITION, pos);
        glLightfv(GL_LIGHT0, GL_AMBIENT,  amb);
        glLightfv(GL_LIGHT0, GL_DIFFUSE,  dif);
        glLightfv(GL_LIGHT0, GL_SPECULAR, spc);
    }

    void setLight1() const {
        GLfloat pos[] = { WELD_X, 2.5f, 0.0f, 1.0f };
        float i = weldLightIntensity;
        GLfloat dif[] = { i * 1.0f, i * 0.8f, i * 0.3f, 1.0f };
        GLfloat spc[] = { i * 1.0f, i * 0.9f, i * 0.5f, 1.0f };
        GLfloat amb[] = { 0.1f,     0.05f,    0.0f,     1.0f };
        glLightfv(GL_LIGHT1, GL_POSITION, pos);
        glLightfv(GL_LIGHT1, GL_DIFFUSE,  dif);
        glLightfv(GL_LIGHT1, GL_SPECULAR, spc);
        glLightfv(GL_LIGHT1, GL_AMBIENT,  amb);
    }

    // Factory overhead light 1 (Left side)
    void setLight2() const {
        GLfloat pos[] = { -3.0f, 3.8f, 0.0f, 1.0f };
        GLfloat dif[] = { 0.6f, 0.55f, 0.5f, 1.0f }; // slightly warm factory light
        GLfloat spc[] = { 0.4f, 0.35f, 0.3f, 1.0f };
        glLightfv(GL_LIGHT2, GL_POSITION, pos);
        glLightfv(GL_LIGHT2, GL_DIFFUSE,  dif);
        glLightfv(GL_LIGHT2, GL_SPECULAR, spc);
    }

    // Factory overhead light 2 (Right side)
    void setLight3() const {
        GLfloat pos[] = {  5.0f, 3.8f, 0.0f, 1.0f };
        GLfloat dif[] = { 0.6f, 0.55f, 0.5f, 1.0f }; // slightly warm factory light
        GLfloat spc[] = { 0.4f, 0.35f, 0.3f, 1.0f };
        glLightfv(GL_LIGHT3, GL_POSITION, pos);
        glLightfv(GL_LIGHT3, GL_DIFFUSE,  dif);
        glLightfv(GL_LIGHT3, GL_SPECULAR, spc);
    }
};

// ============================================================================
// CLASS: ParticleSystem
// Welding spark particles — spawned only during STAGE_WRAPPING,
// physics-updated with gravity, rendered as blended GL_POINTS.
// ============================================================================
class ParticleSystem {
public:
    ParticleSystem() { resetAll(); }

    void init() { resetAll(); }

    // Spawn new sparks (welding only) and integrate physics
    void update(const Timeline& tl, float dt) {
        float t = tl.getTime();
        // Arm retracts during first 20% of WELDING stage (t=70..74).
        // Only spawn sparks once the arm is clear (t > 74) to look realistic.
        const float weldSafeStart = STAGE_PLACE_END + (STAGE_WELD_END - STAGE_PLACE_END) * 0.20f;
        bool welding = (t >= weldSafeStart && t < STAGE_WELD_END);

        // Reset all particles when the scene loops back to start
        if (t < 1.0f) resetAll();

        // Spawn 8 new sparks per frame during active welding
        if (welding) {
            for (int i = 0; i < 8; ++i) spawn();
        }

        // Integrate active particles
        for (int i = 0; i < MAX_PARTICLES; ++i) {
            if (!pool[i].active) continue;
            pool[i].x  += pool[i].vx * dt;
            pool[i].y  += pool[i].vy * dt;
            pool[i].z  += pool[i].vz * dt;
            pool[i].vy -= 9.8f * dt;         // gravity
            pool[i].life -= dt;
            if (pool[i].life <= 0.0f)
                pool[i].active = false;
        }
    }

    // Render all active particles as orange-to-red fading points
    void draw() const {
        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glPointSize(3.5f);

        glBegin(GL_POINTS);
        for (int i = 0; i < MAX_PARTICLES; ++i) {
            if (!pool[i].active) continue;
            float ratio = 1.0f - (pool[i].life / pool[i].maxLife);
            float r = 1.0f;
            float g = lerpF(1.0f, 0.0f, ratio);  // yellow → red
            float b = 0.0f;
            float a = pool[i].life / pool[i].maxLife;
            glColor4f(r, g, b, a);
            glVertex3f(pool[i].x, pool[i].y, pool[i].z);
        }
        glEnd();

        glDisable(GL_BLEND);
        glEnable(GL_LIGHTING);
    }

private:
    struct Particle {
        float x, y, z;
        float vx, vy, vz;
        float life, maxLife;
        bool  active;
    };

    static const int MAX_PARTICLES = 200;
    Particle pool[MAX_PARTICLES];

    void resetAll() {
        for (int i = 0; i < MAX_PARTICLES; ++i)
            pool[i].active = false;
    }

    void spawn() {
        for (int i = 0; i < MAX_PARTICLES; ++i) {
            if (pool[i].active) continue;
            pool[i].x  = WELD_X + randF(-0.15f, 0.15f);
            // Sparks originate at the BOX TOP, not below it
            pool[i].y  = WELD_Y + PART_SIZE * 0.5f;
            pool[i].z  = randF(-0.15f, 0.15f);
            pool[i].vx = randF(-2.0f, 2.0f);
            pool[i].vy = randF( 2.0f, 5.0f);
            pool[i].vz = randF(-2.0f, 2.0f);
            pool[i].life = pool[i].maxLife = randF(0.3f, 0.9f);
            pool[i].active = true;
            return;
        }
    }
};

// ============================================================================
// CLASS: HUD
// 2D overlay: stage label text and a progress bar at the bottom.
// Switches to orthographic projection, draws, then restores 3D.
// ============================================================================
class HUD {
public:
    void draw(const Timeline& tl) const {
        // Switch to 2D orthographic
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        gluOrtho2D(0, windowW, 0, windowH);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();

        glDisable(GL_LIGHTING);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_DEPTH_TEST);

        // Stage name label (upper left, yellow)
        glColor3f(1.0f, 1.0f, 0.2f);
        drawString(15, windowH - 30, tl.getStageName());

        // Timer text
        int secs = (int)tl.getTime();
        int mins = secs / 60;
        secs = secs % 60;
        char timeBuf[32];
        sprintf(timeBuf, "Time: %d:%02d / 2:00", mins, secs);
        glColor3f(0.8f, 0.8f, 0.8f);
        drawString(15, windowH - 55, timeBuf);

        // Progress bar background
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glColor4f(0.2f, 0.2f, 0.2f, 0.7f);
        glBegin(GL_QUADS);
            glVertex2i(10, 10);
            glVertex2i(410, 10);
            glVertex2i(410, 22);
            glVertex2i(10, 22);
        glEnd();

        // Progress bar fill
        int fillW = (int)(400.0f * (tl.getTime() / SCENE_DURATION));
        glColor4f(0.2f, 0.8f, 0.2f, 0.9f);
        glBegin(GL_QUADS);
            glVertex2i(10, 10);
            glVertex2i(10 + fillW, 10);
            glVertex2i(10 + fillW, 22);
            glVertex2i(10, 22);
        glEnd();

        glDisable(GL_BLEND);

        // Restore 3D state
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_LIGHTING);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
    }

private:
    void drawString(int x, int y, const char* s) const {
        glRasterPos2i(x, y);
        while (*s) {
            glutBitmapCharacter(GLUT_BITMAP_HELVETICA_18, *s);
            ++s;
        }
    }
};

// ============================================================================
// CLASS: Scene
// Master integrator that owns all subsystem instances and orchestrates
// the update → draw pipeline each frame.
// ============================================================================
class Scene {
public:
    Scene() {}

    // One-time initialisation after GL context is ready
    void init() {
        textures.init();
        lighting.init();
        particles.init();
        glEnable(GL_DEPTH_TEST);
        glClearColor(0.08f, 0.08f, 0.12f, 1.0f);
    }

    // Per-frame update — advance timeline, then all subsystems.
    // Order matters: arm angles must be computed before the gripper tip
    // is read, and the gripper tip must be set before conveyors updates
    // the part position.
    void update(float dt) {
        timeline.update(dt);
        arm.update(timeline);             // compute joint angles first
        float gx, gy, gz;
        arm.getGripperTip(gx, gy, gz);   // FK → gripper world position
        conveyors.setGripperTip(gx, gy, gz); // hand it to part tracker
        conveyors.update(timeline, dt);   // part position now uses tip
        lighting.update(timeline);
        particles.update(timeline, dt);
    }

    // Per-frame render — exact call order as specified
    void draw() {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glLoadIdentity();

        // Camera & lights
        conveyors.setupCamera();
        lighting.setupLights();

        // Opaque geometry first
        drawFloor();
        conveyors.drawBelt1(textures);
        conveyors.drawBelt2(textures);
        drawShrinkWrapTunnel(timeline);
        drawTransferRamp();
        drawStorageRacks();
        drawInputHopper(timeline);
        drawOutputBin(timeline);
        conveyors.drawPart(timeline, textures);
        arm.draw();

        // Alpha-blended objects last (correct draw order)
        particles.draw();
        lighting.drawScannerBeam(timeline);
        lighting.drawOverheadLamps();

        // 2D overlay on top of everything
        hud.draw(timeline);

        glutSwapBuffers();
    }

    // Handle window resize
    void reshape(int w, int h) {
        windowW = w;
        windowH = h;
        if (h == 0) h = 1;
        glViewport(0, 0, w, h);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluPerspective(45.0f, (float)w / (float)h, 0.1f, 100.0f);
        glMatrixMode(GL_MODELVIEW);
    }

private:
    Timeline        timeline;
    TextureManager  textures;
    RoboticArm      arm;
    ConveyorSystem  conveyors;
    LightingSystem  lighting;
    ParticleSystem  particles;
    HUD             hud;

    // Welding station: a sturdy table whose TOP is at Y=1.0.
    // Box (PART_SIZE=0.5, half=0.25) sits on top → box centre at Y=1.25 = WELD_Y.
    void drawShrinkWrapTunnel(const Timeline& tl) const {
        // Platform table base
        glColor3f(0.20f, 0.20f, 0.22f);
        glPushMatrix();
            glTranslatef(WELD_X, 0.5f, 0.0f);
            drawBox(1.0f, 1.0f, 0.8f);
        glPopMatrix();

        // Platform table top
        glColor3f(0.25f, 0.25f, 0.28f);
        glPushMatrix();
            glTranslatef(WELD_X, 1.03f, 0.0f);
            drawBox(1.05f, 0.06f, 1.05f);  // thin flat surround
        glPopMatrix();

        // Pop-up Dog Pusher mechanism (hidden under table, pops up to push the box)
        float dogX = WELD_X - 0.25f; // default position (left edge of box)
        float dogY = 0.8f;           // hidden under table (table top is 1.0)
        
        if (tl.getStage() == Timeline::EXIT) {
            float tp = tl.stageProgress(110.0f, 120.0f);
            if (tp < 0.15f) {
                // Phase A: Push! Pops up instantly, then moves right
                float td = tp / 0.15f;
                dogY = 1.15f; // pop up above table
                dogX = lerpF(WELD_X - 0.25f, 2.0f - 0.25f, td); // push box to edge
            } else if (tp < 0.25f) {
                // Retract and move back
                float td = (tp - 0.15f) / 0.10f;
                dogY = 0.8f; // hide again
                dogX = lerpF(2.0f - 0.25f, WELD_X - 0.25f, td); // slide back while hidden
            }
        }
        
        // Draw the slot in the table for the pusher to travel through
        glColor3f(0.1f, 0.1f, 0.1f);
        glPushMatrix();
            // Slot goes from X=1.25 to X=1.75. Midpoint is 1.5 (WELD_X). Length is 0.5 + some margin
            glTranslatef(WELD_X + 0.125f, 1.035f, 0.0f); // offset to cover travel path
            drawBox(0.6f, 0.011f, 0.12f);
        glPopMatrix();

        // Draw the dog (a metallic block)
        glColor3f(0.85f, 0.65f, 0.1f); // bright industrial yellow for visibility
        glPushMatrix();
            glTranslatef(dogX, dogY, 0.0f);
            drawBox(0.08f, 0.35f, 0.08f);
        glPopMatrix();

        // Welding nozzle arm above the platform (offset to +Z side)
        glColor3f(0.32f, 0.32f, 0.36f);
        glPushMatrix();
            glTranslatef(WELD_X + 0.3f, 1.6f, 0.5f);
            drawBox(0.1f, 1.2f, 0.1f);    // vertical strut
        glPopMatrix();
        glPushMatrix();
            glTranslatef(WELD_X + 0.3f, 2.15f, 0.25f);
            drawBox(0.1f, 0.1f, 0.6f);    // horizontal arm toward centre
        glPopMatrix();
        // Nozzle tip pointing down
        glColor3f(0.8f, 0.2f, 0.2f);
        glPushMatrix();
            glTranslatef(WELD_X + 0.3f, 1.85f, -0.05f);
            drawBox(0.08f, 0.35f, 0.08f);
        glPopMatrix();
    }

    void drawTransferRamp() const {
        // Ramp connects X=2.0, Y=1.0 down to X=BELT2_START_X (3.0), Y=BELT_SURFACE_Y (0.0)
        float startX = 2.0f; // Exactly at the edge of the welding platform
        float endX = BELT2_START_X;
        float startY = 1.0f;
        float endY = BELT_SURFACE_Y;
        
        float midX = (startX + endX) / 2.0f;
        float midY = (startY + endY) / 2.0f;
        
        float dx = endX - startX;
        float dy = endY - startY; 
        float length = sqrt(dx*dx + dy*dy);
        float angle = atan2(dy, dx) * 180.0f / M_PI; 
        
        glColor3f(0.3f, 0.3f, 0.35f); 
        glPushMatrix();
            glTranslatef(midX, midY, 0.0f);
            glRotatef(angle, 0, 0, 1);
            // Draw the ramp plate
            drawBox(length, 0.05f, 0.8f);
            // Draw ramp side rails (yellow warning)
            glColor3f(0.8f, 0.8f, 0.1f);
            glPushMatrix(); glTranslatef(0, 0.05f, 0.38f); drawBox(length, 0.1f, 0.04f); glPopMatrix();
            glPushMatrix(); glTranslatef(0, 0.05f, -0.38f); drawBox(length, 0.1f, 0.04f); glPopMatrix();
        glPopMatrix();
    }

    // Storage racks in the background with processed boxes on them
    void drawStorageRacks() const {
        // Place racks at Z = -4.5 (near the back wall)
        const float RACK_Z = -4.5f;
        const int NUM_RACKS = 3; // side by side
        const float RACK_W = 4.0f;
        const float RACK_D = 0.8f;
        const float RACK_H = 3.5f;
        const float SHELF_Y[] = { 0.4f, 1.4f, 2.4f, 3.4f };

        glEnable(GL_COLOR_MATERIAL);
        for (int r = 0; r < NUM_RACKS; ++r) {
            float rx = -5.0f + r * 4.5f; // space them out
            
            // Rack frame (blue/gray industrial steel)
            glColor3f(0.15f, 0.25f, 0.35f);
            
            // Vertical posts
            glPushMatrix(); glTranslatef(rx - RACK_W/2, RACK_H/2, RACK_Z - RACK_D/2); drawBox(0.1f, RACK_H, 0.1f); glPopMatrix();
            glPushMatrix(); glTranslatef(rx + RACK_W/2, RACK_H/2, RACK_Z - RACK_D/2); drawBox(0.1f, RACK_H, 0.1f); glPopMatrix();
            glPushMatrix(); glTranslatef(rx - RACK_W/2, RACK_H/2, RACK_Z + RACK_D/2); drawBox(0.1f, RACK_H, 0.1f); glPopMatrix();
            glPushMatrix(); glTranslatef(rx + RACK_W/2, RACK_H/2, RACK_Z + RACK_D/2); drawBox(0.1f, RACK_H, 0.1f); glPopMatrix();
            
            // Shelves
            glColor3f(0.4f, 0.4f, 0.45f);
            for (int s = 0; s < 4; ++s) {
                glPushMatrix();
                    glTranslatef(rx, SHELF_Y[s], RACK_Z);
                    drawBox(RACK_W + 0.1f, 0.05f, RACK_D + 0.1f);
                glPopMatrix();
            }

            // Boxes on shelves
            // We use the WELDED_PART texture to show finished products
            textures.bind(TextureManager::WELDED_PART);
            glColor3f(0.85f, 0.85f, 0.9f);

            for (int s = 0; s < 3; ++s) {
                float boxY = SHELF_Y[s] + 0.025f + PART_SIZE * 0.5f;
                // 5 boxes per shelf max
                for (int b = 0; b < 5; ++b) {
                    // pseudo-random missing boxes
                    int hash = r * 17 + s * 31 + b * 7;
                    if (hash % 5 == 0) continue; // skip 20% of spots

                    float bx = rx - RACK_W/2 + 0.4f + b * 0.8f;
                    
                    glPushMatrix();
                        glTranslatef(bx, boxY, RACK_Z);
                        // slight rotation for organic feel
                        glRotatef((hash % 10 - 5) * 1.5f, 0, 1, 0);
                        drawTexturedBox(PART_SIZE, PART_SIZE, PART_DEPTH, 0.0f);
                    glPopMatrix();
                }
            }
            glDisable(GL_TEXTURE_2D);
        }
    }

    // Large textured floor quad — slightly below belt bottom (BELT_Y-0.2=-0.40)
    void drawFloor() const {
        textures.bind(TextureManager::FLOOR);
        glColor3f(1.0f, 1.0f, 1.0f);
        glNormal3f(0.0f, 1.0f, 0.0f);
        glBegin(GL_QUADS);
            glTexCoord2f(0.0f, 0.0f); glVertex3f(-10.0f, -0.42f, -15.0f);
            glTexCoord2f(6.0f, 0.0f); glVertex3f( 12.0f, -0.42f, -15.0f);
            glTexCoord2f(6.0f, 6.0f); glVertex3f( 12.0f, -0.42f,  5.0f);
            glTexCoord2f(0.0f, 6.0f); glVertex3f(-10.0f, -0.42f,  5.0f);
        glEnd();
        textures.unbind();
    }

    // ── Shared helper: draws the X-ray scanner arch body ────────────────────
    // cx = X centre of tunnel; box travels through it along X-axis
    // isActive: when true, shows amber scanning light, else green idle
    void drawScannerTunnel(float cx, bool isActive) const {
        // Geometry constants
        const float tw  = 0.55f; // tunnel depth in X
        const float hz  = 0.72f; // half-width in Z (clearance around belt)
        const float oh  = 0.85f; // inner opening height (box + clearance)
        const float st  = 0.16f; // shell thickness
        const float gy  = BELT_Y; // ground level

        // ─── Main shell: painted dark blue-grey ──────────────────────────
        glColor3f(0.22f, 0.26f, 0.32f);

        // Left wall (Z– side)
        glPushMatrix();
            glTranslatef(cx, gy + (oh + st) * 0.5f, -(hz + st * 0.5f));
            drawBox(tw, oh + st, st);
        glPopMatrix();
        // Right wall (Z+ side)
        glPushMatrix();
            glTranslatef(cx, gy + (oh + st) * 0.5f, hz + st * 0.5f);
            drawBox(tw, oh + st, st);
        glPopMatrix();
        // Top beam
        glPushMatrix();
            glTranslatef(cx, gy + oh + st * 0.5f, 0.0f);
            drawBox(tw, st, hz * 2.0f + st * 2.0f);
        glPopMatrix();
        // Bottom sill (under belt for clean base)
        glPushMatrix();
            glTranslatef(cx, gy - st * 0.5f, 0.0f);
            drawBox(tw, st, hz * 2.0f + st * 2.0f);
        glPopMatrix();

        // ─── Dark tunnel interior (gives depth illusion) ─────────────────
        glColor3f(0.04f, 0.04f, 0.06f);
        glPushMatrix();
            glTranslatef(cx, gy + oh * 0.5f, 0.0f);
            drawBox(tw - 0.02f, oh, hz * 2.0f);
        glPopMatrix();

        // ─── Side panel details (vents / branding strips) ────────────────
        glColor3f(0.16f, 0.18f, 0.23f);
        // Horizontal accent stripes on left wall
        for (int i = 0; i < 3; ++i) {
            glPushMatrix();
                glTranslatef(cx, gy + 0.15f + i * 0.28f, -(hz + st + 0.01f));
                drawBox(tw * 0.85f, 0.04f, 0.01f);
            glPopMatrix();
            // mirror on right wall
            glPushMatrix();
                glTranslatef(cx, gy + 0.15f + i * 0.28f, hz + st + 0.01f);
                drawBox(tw * 0.85f, 0.04f, 0.01f);
            glPopMatrix();
        }

        // ─── Status light bar on top ──────────────────────────────────────
        // Green = idle, Amber = active (box inside / scanning)
        if (isActive)
            glColor3f(1.0f, 0.55f, 0.0f);   // amber
        else
            glColor3f(0.05f, 0.85f, 0.25f);  // green
        glPushMatrix();
            glTranslatef(cx, gy + oh + st + 0.08f, 0.0f);
            drawBox(tw * 0.75f, 0.12f, hz * 1.6f);
        glPopMatrix();

        // ─── Thin glow rim around status light ───────────────────────────
        if (isActive)
            glColor3f(0.6f, 0.3f, 0.0f);
        else
            glColor3f(0.02f, 0.4f, 0.12f);
        glPushMatrix();
            glTranslatef(cx, gy + oh + st + 0.08f, 0.0f);
            drawBox(tw * 0.78f, 0.16f, hz * 1.65f);
        glPopMatrix();
        // redraw brighter bar on top
        if (isActive)
            glColor3f(1.0f, 0.55f, 0.0f);
        else
            glColor3f(0.05f, 0.85f, 0.25f);
        glPushMatrix();
            glTranslatef(cx, gy + oh + st + 0.08f, 0.0f);
            drawBox(tw * 0.74f, 0.10f, hz * 1.58f);
        glPopMatrix();
    }

    // ── Input Scanner: belt-level tunnel at Belt 1 start ────────────────────
    // Box 1 comes out during CONVEYOR_IN, Box 2 comes out during SCAN stage.
    void drawInputHopper(const Timeline& tl) const {
        const float cx = BELT1_START_X - 0.3f; // tunnel centre in X

        // Determine active state (box currently inside tunnel)
        bool active = false;
        if (tl.getStage() == Timeline::CONVEYOR_IN)
            active = tl.stageProgress(0.0f, 20.0f) < 0.15f;
        else if (tl.getStage() == Timeline::SCAN)
            active = tl.stageProgress(95.0f, 110.0f) < 0.18f;

        drawScannerTunnel(cx, active);


        // ── Box 2: emerges when Box 1 reaches SCAN stage ─────────────────
        // It travels the full Belt 1 length during SCAN(95-110) + EXIT(110-120).
        bool box2Stage = (tl.getStage() == Timeline::SCAN ||
                          tl.getStage() == Timeline::EXIT);
        if (box2Stage) {
            float elapsed = tl.getTime() - 95.0f; // 0 at SCAN start
            float duration = 25.0f;               // 25 s to traverse belt 1
            float prog = elapsed / duration;
            if (prog < 0.0f) prog = 0.0f;
            if (prog > 1.0f) prog = 1.0f;

            float bx = lerpF(cx + 0.3f, BELT1_END_X, prog);

            glColor3f(0.6f, 0.6f, 0.65f); // same grey-blue as Box 1
            glPushMatrix();
                glTranslatef(bx, BELT_SURFACE_Y + PART_SIZE * 0.5f, 0.0f);
                drawBox(PART_SIZE, PART_SIZE, PART_DEPTH);
            glPopMatrix();
        }
    }

    // ── Output Scanner: belt-level tunnel at Belt 2 end ─────────────────────
    // Box enters it at the end of EXIT stage and disappears inside.
    void drawOutputBin(const Timeline& tl) const {
        const float cx = BELT2_END_X + 0.3f; // tunnel centre in X

        bool active = false;
        if (tl.getStage() == Timeline::EXIT)
            active = tl.stageProgress(110.0f, 120.0f) > 0.78f;

        drawScannerTunnel(cx, active);
        // conveyors.drawPart() owns the box riding Belt 2 — no duplicate needed here
    }
};

// ============================================================================
// FREE FUNCTION: drawBox
// Draws an axis-aligned box centred at the origin with dimensions w × h × d.
// All 6 faces have correct outward normals and (0,0)-(1,1) tex coords.
// Used by every class that needs box geometry.
// ============================================================================
void drawBox(float w, float h, float d) {
    float hw = w * 0.5f;
    float hh = h * 0.5f;
    float hd = d * 0.5f;

    glBegin(GL_QUADS);
        // Front face (+Z)
        glNormal3f(0.0f, 0.0f, 1.0f);
        glTexCoord2f(0.0f, 0.0f); glVertex3f(-hw, -hh,  hd);
        glTexCoord2f(1.0f, 0.0f); glVertex3f( hw, -hh,  hd);
        glTexCoord2f(1.0f, 1.0f); glVertex3f( hw,  hh,  hd);
        glTexCoord2f(0.0f, 1.0f); glVertex3f(-hw,  hh,  hd);

        // Back face (-Z)
        glNormal3f(0.0f, 0.0f, -1.0f);
        glTexCoord2f(0.0f, 0.0f); glVertex3f( hw, -hh, -hd);
        glTexCoord2f(1.0f, 0.0f); glVertex3f(-hw, -hh, -hd);
        glTexCoord2f(1.0f, 1.0f); glVertex3f(-hw,  hh, -hd);
        glTexCoord2f(0.0f, 1.0f); glVertex3f( hw,  hh, -hd);

        // Top face (+Y)
        glNormal3f(0.0f, 1.0f, 0.0f);
        glTexCoord2f(0.0f, 0.0f); glVertex3f(-hw,  hh, -hd);
        glTexCoord2f(1.0f, 0.0f); glVertex3f(-hw,  hh,  hd);
        glTexCoord2f(1.0f, 1.0f); glVertex3f( hw,  hh,  hd);
        glTexCoord2f(0.0f, 1.0f); glVertex3f( hw,  hh, -hd);

        // Bottom face (-Y)
        glNormal3f(0.0f, -1.0f, 0.0f);
        glTexCoord2f(0.0f, 0.0f); glVertex3f(-hw, -hh,  hd);
        glTexCoord2f(1.0f, 0.0f); glVertex3f(-hw, -hh, -hd);
        glTexCoord2f(1.0f, 1.0f); glVertex3f( hw, -hh, -hd);
        glTexCoord2f(0.0f, 1.0f); glVertex3f( hw, -hh,  hd);

        // Right face (+X)
        glNormal3f(1.0f, 0.0f, 0.0f);
        glTexCoord2f(0.0f, 0.0f); glVertex3f( hw, -hh,  hd);
        glTexCoord2f(1.0f, 0.0f); glVertex3f( hw, -hh, -hd);
        glTexCoord2f(1.0f, 1.0f); glVertex3f( hw,  hh, -hd);
        glTexCoord2f(0.0f, 1.0f); glVertex3f( hw,  hh,  hd);

        // Left face (-X)
        glNormal3f(-1.0f, 0.0f, 0.0f);
        glTexCoord2f(0.0f, 0.0f); glVertex3f(-hw, -hh, -hd);
        glTexCoord2f(1.0f, 0.0f); glVertex3f(-hw, -hh,  hd);
        glTexCoord2f(1.0f, 1.0f); glVertex3f(-hw,  hh,  hd);
        glTexCoord2f(0.0f, 1.0f); glVertex3f(-hw,  hh, -hd);
    glEnd();
}

// ============================================================================
// FREE FUNCTION: drawTexturedBox
// Draws an axis-aligned box with explicit texture coordinates and an optional
// U-coordinate offset (used for conveyor belt animation).
// ============================================================================
void drawTexturedBox(float w, float h, float d, float uOff) {
    float hw = w * 0.5f, hh = h * 0.5f, hd = d * 0.5f;

    glBegin(GL_QUADS);
        // Front (+Z)
        glNormal3f(0, 0, 1);
        glTexCoord2f(0 + uOff, 0); glVertex3f(-hw, -hh,  hd);
        glTexCoord2f(1 + uOff, 0); glVertex3f( hw, -hh,  hd);
        glTexCoord2f(1 + uOff, 1); glVertex3f( hw,  hh,  hd);
        glTexCoord2f(0 + uOff, 1); glVertex3f(-hw,  hh,  hd);

        // Back (-Z)
        glNormal3f(0, 0, -1);
        glTexCoord2f(0 + uOff, 0); glVertex3f( hw, -hh, -hd);
        glTexCoord2f(1 + uOff, 0); glVertex3f(-hw, -hh, -hd);
        glTexCoord2f(1 + uOff, 1); glVertex3f(-hw,  hh, -hd);
        glTexCoord2f(0 + uOff, 1); glVertex3f( hw,  hh, -hd);

        // Top (+Y)
        glNormal3f(0, 1, 0);
        glTexCoord2f(0 + uOff, 0); glVertex3f(-hw, hh, -hd);
        glTexCoord2f(1 + uOff, 0); glVertex3f(-hw, hh,  hd);
        glTexCoord2f(1 + uOff, 1); glVertex3f( hw, hh,  hd);
        glTexCoord2f(0 + uOff, 1); glVertex3f( hw, hh, -hd);

        // Bottom (-Y)
        glNormal3f(0, -1, 0);
        glTexCoord2f(0 + uOff, 0); glVertex3f(-hw, -hh,  hd);
        glTexCoord2f(1 + uOff, 0); glVertex3f(-hw, -hh, -hd);
        glTexCoord2f(1 + uOff, 1); glVertex3f( hw, -hh, -hd);
        glTexCoord2f(0 + uOff, 1); glVertex3f( hw, -hh,  hd);

        // Right (+X)
        glNormal3f(1, 0, 0);
        glTexCoord2f(0 + uOff, 0); glVertex3f(hw, -hh,  hd);
        glTexCoord2f(1 + uOff, 0); glVertex3f(hw, -hh, -hd);
        glTexCoord2f(1 + uOff, 1); glVertex3f(hw,  hh, -hd);
        glTexCoord2f(0 + uOff, 1); glVertex3f(hw,  hh,  hd);

        // Left (-X)
        glNormal3f(-1, 0, 0);
        glTexCoord2f(0 + uOff, 0); glVertex3f(-hw, -hh, -hd);
        glTexCoord2f(1 + uOff, 0); glVertex3f(-hw, -hh,  hd);
        glTexCoord2f(1 + uOff, 1); glVertex3f(-hw,  hh,  hd);
        glTexCoord2f(0 + uOff, 1); glVertex3f(-hw,  hh, -hd);
    glEnd();
}

// ============================================================================
// GLOBAL GLUT CALLBACKS & MAIN
// Only gScene and gLastTime live at global scope (plus windowW/H above).
// ============================================================================
Scene* gScene    = 0;     // single scene instance pointer
float  gLastTime = 0.0f;  // last frame timestamp (seconds)

// GLUT display callback — delegates to the scene
void displayCallback() {
    gScene->draw();
}

// GLUT reshape callback — delegates to the scene
void reshapeCallback(int w, int h) {
    gScene->reshape(w, h);
}

// GLUT timer callback — computes deltaTime, updates scene, re-triggers
void timerCallback(int value) {
    (void)value;
    float now = glutGet(GLUT_ELAPSED_TIME) / 1000.0f;
    float dt  = now - gLastTime;
    gLastTime = now;
    if (dt > 0.05f) dt = 0.05f;  // cap to avoid jumps after debug pauses

    gScene->update(dt);
    glutPostRedisplay();
    glutTimerFunc(16, timerCallback, 0);  // ~60 fps
}

// ---- Entry point ----
int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutInitWindowSize(1280, 720);
    glutInitWindowPosition(100, 100);
    glutCreateWindow("Factory Automation & Robotics");

    // Create and initialise the scene (stack-allocated, lives until exit)
    Scene scene;
    gScene = &scene;
    scene.init();

    gLastTime = glutGet(GLUT_ELAPSED_TIME) / 1000.0f;

    glutDisplayFunc(displayCallback);
    glutReshapeFunc(reshapeCallback);
    glutTimerFunc(16, timerCallback, 0);

    glutMainLoop();
    return 0;
}
