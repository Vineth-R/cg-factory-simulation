# 🏭 Factory Automation & Robotics — CG Module Presentation Guide

> **Total time:** 10 minutes &nbsp;|&nbsp; **5 members × 2 minutes each**  
> **Language/API:** C++ · OpenGL (Legacy / Fixed-Function Pipeline) · GLUT  
> **Build command (macOS):** `g++ main.cpp -o factory -framework OpenGL -framework GLUT -Wno-deprecated`

---

## Project Overview

A fully animated, looping 3D factory simulation demonstrating a complete industrial production pipeline:

```
[Input Scanner] → Belt 1 → Robotic Arm Pick → Rotate → Welding Station
                 → Quality Laser Scanner → Transfer Ramp → Belt 2 → [Output Scanner]
```

The 120-second animation loop passes through **6 discrete stages**, each driven by a central `Timeline` state machine. Every major CG concept in the OpenGL fixed-function pipeline is deliberately exercised.

---

---

## Member 1 — Scene Architecture, Hierarchical Transforms & Robotic Arm Kinematics

### CG Concept: Hierarchical Modelling with `glPushMatrix` / `glPopMatrix`

**Explanation (2 min):**  
Explain how 3D articulated objects are built using a parent-child transform chain. Each joint transforms in its own local coordinate system, so rotating the shoulder automatically moves the elbow and gripper. This is the foundation of all skeletal animation in CG.

---

### Code to Present

**The 5-joint arm hierarchy (`main.cpp` Lines 436–459):**
```cpp
void draw() const {
    glPushMatrix();                               // ARM ROOT
        glRotatef(baseRotY, 0.0f, 1.0f, 0.0f);  // Base spins around Y
        drawBase();

        glPushMatrix();                           // SHOULDER joint
            glTranslatef(0.0f, 0.5f, 0.0f);
            glRotatef(shoulderAngle, 0.0f, 0.0f, 1.0f);
            drawUpperArm();

            glPushMatrix();                       // ELBOW joint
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
```

**Forward Kinematics — computing the gripper world position (Lines 419–432):**
```cpp
void getGripperTip(float& wx, float& wy, float& wz) const {
    float SA = shoulderAngle * (float)(M_PI / 180.0);
    float EA = elbowAngle    * (float)(M_PI / 180.0);
    float BY = baseRotY      * (float)(M_PI / 180.0);

    // Tip in arm-local frame: R_Z(angle) * (0,1,0) = (-sin, cos, 0)
    float lx = -sinf(SA) - 0.8f * sinf(SA + EA);
    float ly =  0.5f + cosf(SA) + 0.8f * cosf(SA + EA);

    // Apply base Y rotation
    wx =  lx * cosf(BY);
    wy =  ly;
    wz = -lx * sinf(BY);
}
```

**Gripper claw open/close (Lines 537–550):**
```cpp
// Left claw rotates on pivot at z=+0.22 — straddling the box
glPushMatrix();
    glTranslatef(0.0f, -0.06f,  0.22f);
    glRotatef( gripperAngle, 1.0f, 0.0f, 0.0f);
    glTranslatef(0.0f, -0.18f, 0.0f);
    drawBox(0.09f, 0.36f, 0.07f);
glPopMatrix();
```

### Key Points to Emphasise
| Concept | Where Used |
|---------|-----------|
| **Matrix stack** (`glPushMatrix`/`glPopMatrix`) | Arm segments, scanner head, ramp geometry |
| **Translation + Rotation order matters** | `glTranslate` then `glRotate` ≠ `glRotate` then `glTranslate` |
| **Forward Kinematics** | `getGripperTip()` — trigonometric chain resolution |
| **State machine control** | `Timeline::Stage` drives all joint angle targets |

### Technologies
- `glPushMatrix()` / `glPopMatrix()` — OpenGL matrix stack
- `glRotatef()` / `glTranslatef()` — affine transforms
- Linear interpolation (`lerpF`) for smooth joint animation

---

---

## Member 2 — Lighting Model, Materials & Shading

### CG Concept: Phong Lighting Model with Multiple Dynamic Light Sources

**Explanation (2 min):**  
OpenGL's fixed-function pipeline implements the **Phong reflection model** — ambient + diffuse + specular components — evaluated per-vertex. The project uses **4 simultaneous light sources** with different roles, including a dynamic welding spotlight that fades in/out, and emissive materials for glowing objects.

---

### Code to Present

**4-light setup — ambient, welding spot, 2 factory overheads (Lines 921–951):**
```cpp
void init() {
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);   // Global ambient fill light
    glEnable(GL_LIGHT2);   // Overhead lamp — left
    glEnable(GL_LIGHT3);   // Overhead lamp — right
    glEnable(GL_NORMALIZE);
    glEnable(GL_COLOR_MATERIAL);
    glColorMaterial(GL_FRONT, GL_AMBIENT_AND_DIFFUSE);
}

void setupLights() const {
    setLight0();
    setLight2();
    setLight3();
    if (weldLightActive) {
        glEnable(GL_LIGHT1);   // Dynamic welding spotlight
        setLight1();
    } else {
        glDisable(GL_LIGHT1);
    }
}
```

**Dynamic welding light — warm orange colour ramps up during welding (Lines 1205–1215):**
```cpp
void setLight1() const {
    GLfloat pos[] = { WELD_X, 2.5f, 0.0f, 1.0f };
    float i = weldLightIntensity;               // 0→1 fade-in
    GLfloat dif[] = { i*1.0f, i*0.8f, i*0.3f, 1.0f }; // warm orange
    GLfloat spc[] = { i*1.0f, i*0.9f, i*0.5f, 1.0f };
    glLightfv(GL_LIGHT1, GL_POSITION, pos);
    glLightfv(GL_LIGHT1, GL_DIFFUSE,  dif);
    glLightfv(GL_LIGHT1, GL_SPECULAR, spc);
}
```

**Emissive material for glowing lamp bulb (Lines 985–994):**
```cpp
GLfloat bulbEmis[] = { 1.0f, 0.95f, 0.8f, 1.0f };
glMaterialfv(GL_FRONT, GL_EMISSION, bulbEmis); // Self-lit — ignores external lights
glColor3f(1.0f, 0.95f, 0.8f);
drawBox(0.2f, 0.1f, 0.2f);                     // glowing bulb

GLfloat noEmis[] = { 0.0f, 0.0f, 0.0f, 1.0f };
glMaterialfv(GL_FRONT, GL_EMISSION, noEmis);    // Reset emission
```

**Polished metal material on the box (Lines 605–612):**
```cpp
GLfloat amb[]  = { 0.2f, 0.2f, 0.25f, 1.0f };
GLfloat diff[] = { 0.5f, 0.5f, 0.6f,  1.0f };
GLfloat spec[] = { 0.9f, 0.9f, 1.0f,  1.0f }; // strong specular highlight
GLfloat shin[] = { 64.0f };                    // tight highlight
glMaterialfv(GL_FRONT, GL_AMBIENT,   amb);
glMaterialfv(GL_FRONT, GL_DIFFUSE,   diff);
glMaterialfv(GL_FRONT, GL_SPECULAR,  spec);
glMaterialfv(GL_FRONT, GL_SHININESS, shin);
```

### Key Points to Emphasise
| Concept | Details |
|---------|---------|
| **Phong model** | Ambient (`GL_AMBIENT`) + Diffuse (`GL_DIFFUSE`) + Specular (`GL_SPECULAR`) |
| **Point vs positional lights** | `w=1.0` in position → positional light; `w=0` → directional |
| **Dynamic light switching** | `GL_LIGHT1` toggled on/off by welding stage |
| **Emissive material** | `GL_EMISSION` for lamp bulbs — self-illuminated objects |
| **`GL_NORMALIZE`** | Auto-normalises normals after scaling transforms |

### Technologies
- `glLightfv()` — per-light colour/position
- `glMaterialfv()` — per-surface material properties
- `GL_COLOR_MATERIAL` — fast ambient+diffuse from `glColor3f`

---

---

## Member 3 — Procedural Texture Generation & Texture Mapping

### CG Concept: Procedural Texture Synthesis and UV Mapping

**Explanation (2 min):**  
Instead of loading image files, all textures are **generated in code** by writing pixel arrays in CPU memory and uploading to the GPU. UV coordinates are manually assigned to each polygon face to control how the texture maps onto the geometry — including scrolling UV offsets to animate the moving conveyor belt.

---

### Code to Present

**Procedural checkerboard floor texture (Lines 237–251):**
```cpp
void makeFloorTex() {
    const int SZ = 32;
    unsigned char data[SZ * SZ * 3];
    for (int y = 0; y < SZ; ++y) {
        for (int x = 0; x < SZ; ++x) {
            int i = (y * SZ + x) * 3;
            bool light = ((x / 4 + y / 4) % 2 == 0); // 4×4 tile alternation
            if (light) {
                data[i] = 160; data[i+1] = 160; data[i+2] = 165; // light grey
            } else {
                data[i] = 130; data[i+1] = 130; data[i+2] = 135; // dark grey
            }
        }
    }
    uploadTexture(FLOOR, SZ, SZ, data, GL_REPEAT); // tiled repeat mode
}
```

**Conveyor belt stripe texture (Lines 187–199):**
```cpp
void makeConveyorTex() {
    const int SZ = 16;
    unsigned char data[SZ * SZ * 3];
    for (int y = 0; y < SZ; ++y) {
        bool dark = ((y / 2) % 2 == 0); // alternating 2px stripes
        unsigned char v = dark ? 40 : 10;
        for (int x = 0; x < SZ; ++x) {
            int i = (y * SZ + x) * 3;
            data[i] = data[i+1] = data[i+2] = v;
        }
    }
    uploadTexture(CONVEYOR, SZ, SZ, data, GL_REPEAT);
}
```

**GPU texture upload with filtering (Lines 174–184):**
```cpp
void uploadTexture(int slot, int w, int h, unsigned char* data, GLint wrap) {
    glGenTextures(1, &textures[slot]);
    glBindTexture(GL_TEXTURE_2D, textures[slot]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);   // GL_REPEAT or GL_CLAMP
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); // bilinear
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, data);
}
```

**Scrolling UV animation on belt top face (Lines 820–827):**
```cpp
// beltUOffset increases every frame → stripes appear to move!
glBegin(GL_QUADS);
    glNormal3f(0.0f, 1.0f, 0.0f);
    glTexCoord2f(0.0f + beltUOffset, 0.0f); glVertex3f(x0, y1, z0);
    glTexCoord2f(3.0f + beltUOffset, 0.0f); glVertex3f(x1, y1, z0);
    glTexCoord2f(3.0f + beltUOffset, 1.0f); glVertex3f(x1, y1, z1);
    glTexCoord2f(0.0f + beltUOffset, 1.0f); glVertex3f(x0, y1, z1);
glEnd();
```

**Pre/post weld texture switch on box (Lines 600–603):**
```cpp
// Box appearance changes after welding completes
if (tl.getTime() < STAGE_WELD_END)
    tex.bind(TextureManager::UNWELDED_PART); // rough grey noise
else
    tex.bind(TextureManager::WELDED_PART);  // polished metal highlight band
```

### Key Points to Emphasise
| Concept | Details |
|---------|---------|
| **Procedural generation** | CPU pixel math → GPU — no image files needed |
| **`GL_REPEAT` vs `GL_CLAMP`** | Floor/belt tile; box faces clamp at edges |
| **Bilinear filtering** | `GL_LINEAR` — smooth interpolation between texels |
| **UV coordinates** | `glTexCoord2f(s, t)` before each `glVertex` |
| **Scrolling UVs** | `beltUOffset` shifts U each frame to animate motion |

### Technologies
- `glGenTextures()`, `glBindTexture()`, `glTexImage2D()` — texture object lifecycle
- `glTexParameteri()` — filtering and wrapping modes
- `glTexCoord2f()` — manual UV assignment per vertex

---

---

## Member 4 — Alpha Blending, Transparency & Particle System

### CG Concept: Alpha Blending, Additive Blending & Particle-Based Effects

**Explanation (2 min):**  
Transparency in OpenGL is achieved through **alpha blending** — the GPU combines incoming fragment colour with the existing framebuffer colour using a configurable equation. The project uses two blend modes: standard alpha for HUD overlays and **additive blending** for glow effects (light shafts, laser beam), where colours add together to simulate emissive light. A **pool-based particle system** simulates welding sparks with Newtonian physics.

---

### Code to Present

**Additive blending for laser beam glow (Lines 1129–1132):**
```cpp
glDisable(GL_LIGHTING);
glEnable(GL_BLEND);
glBlendFunc(GL_SRC_ALPHA, GL_ONE); // Additive — adds colour to buffer
glDepthMask(GL_FALSE);             // Don't write to depth: transparent
```

**Laser fan beam — triangles with alpha gradient (Lines 1141–1152):**
```cpp
// Core red beam fan (high alpha)
glColor4f(1.0f, 0.05f, 0.05f, 0.60f);
glBegin(GL_TRIANGLES);
    glVertex3f(headX, beamTop, 0.0f);          // apex at scanner head
    glVertex3f(headX - 0.005f, beamBot, -0.3f); // spreads out in Z
    glVertex3f(headX - 0.005f, beamBot,  0.3f);
glEnd();

// Outer glow (low alpha — softer halo)
glColor4f(1.0f, 0.15f, 0.1f, 0.20f);
glBegin(GL_TRIANGLES);
    glVertex3f(headX, beamTop, 0.0f);
    glVertex3f(headX - 0.03f, beamBot, -0.35f);
    glVertex3f(headX - 0.03f, beamBot,  0.35f);
glEnd();
```

**Volumetric light shaft from overhead lamps (Lines 1016–1040):**
```cpp
// Alpha fades from top (0.08) to bottom (0.0) — per-vertex alpha
glBegin(GL_QUADS);
    // Front face of the light cone
    glColor4f(1.0f, 0.9f, 0.6f, 0.08f); glVertex3f(-topR, 0.0f, topR);
    glColor4f(1.0f, 0.9f, 0.6f, 0.08f); glVertex3f( topR, 0.0f, topR);
    glColor4f(1.0f, 0.9f, 0.6f, 0.00f); glVertex3f( botR, botY, botR); // fades out
    glColor4f(1.0f, 0.9f, 0.6f, 0.00f); glVertex3f(-botR, botY, botR);
glEnd();
```

**Particle system — physics integration (Lines 1265–1275):**
```cpp
for (int i = 0; i < MAX_PARTICLES; ++i) {
    if (!pool[i].active) continue;
    pool[i].x  += pool[i].vx * dt;   // Euler integration
    pool[i].y  += pool[i].vy * dt;
    pool[i].z  += pool[i].vz * dt;
    pool[i].vy -= 9.8f * dt;         // Gravity: a = -g
    pool[i].life -= dt;
    if (pool[i].life <= 0.0f) pool[i].active = false;
}
```

**Particle rendering — `GL_POINTS` with colour fade (Lines 1286–1296):**
```cpp
glPointSize(3.5f);
glBegin(GL_POINTS);
for (int i = 0; i < MAX_PARTICLES; ++i) {
    float ratio = 1.0f - (pool[i].life / pool[i].maxLife);
    float r = 1.0f;
    float g = lerpF(1.0f, 0.0f, ratio); // yellow → red over lifetime
    float a = pool[i].life / pool[i].maxLife; // fades out as particle dies
    glColor4f(r, g, 0.0f, a);
    glVertex3f(pool[i].x, pool[i].y, pool[i].z);
}
glEnd();
```

### Key Points to Emphasise
| Concept | Details |
|---------|---------|
| **`GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA`** | Standard transparency blend |
| **`GL_SRC_ALPHA, GL_ONE`** | Additive blend — brighter where multiple layers overlap |
| **`glDepthMask(GL_FALSE)`** | Transparent objects don't occlude each other in depth buffer |
| **Object pool pattern** | Fixed array of `MAX_PARTICLES=200`, reuse slots (`active` flag) |
| **Euler integration** | `pos += vel * dt`, `vy -= 9.8 * dt` — simple physics step |
| **Per-vertex colour** | `glColor4f` before each vertex allows smooth alpha gradients |

### Technologies
- `glEnable(GL_BLEND)` + `glBlendFunc()` — blend equation
- `glDepthMask(GL_FALSE)` — depth buffer control
- `glPointSize()` + `GL_POINTS` — point sprite rendering
- `glColor4f()` — per-vertex RGBA

---

---

## Member 5 — 3D Scene Composition, Animation State Machine & HUD Projection

### CG Concept: Projection Matrices, View Camera, Animation Loop & 2D Overlay

**Explanation (2 min):**  
Cover three related CG pillars: (1) **Perspective projection** with `gluPerspective` and the camera view with `gluLookAt`, (2) the **animation state machine** (`Timeline`) that turns wall-clock time into deterministic scene behaviour, and (3) **orthographic projection** for the 2D HUD overlay — switching between 3D perspective and 2D screen-space within the same frame.

---

### Code to Present

**Perspective camera setup with `gluLookAt` (Lines ~768–791 in `ConveyorSystem`):**
```cpp
void setupCamera() const {
    // These camera positions are precomputed to give the best factory view
    struct CamPos { float ex, ey, ez, cx, cy, cz; };
    static const CamPos POSES[] = {
        { -2.0f, 5.0f,  8.0f,  0.0f, 1.0f, 0.0f },  // wide overview
        {  1.5f, 3.5f,  6.0f,  1.5f, 1.0f, 0.0f },  // welding close-up
        // ...
    };
    // gluLookAt defines: eye position, look-at target, up vector
    gluLookAt(eye.x, eye.y, eye.z,
              center.x, center.y, center.z,
              0.0f, 1.0f, 0.0f);
}
```

**Projection matrix in `reshape` (Lines 1454–1462):**
```cpp
void reshape(int w, int h) {
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45.0f,           // Field of view (degrees)
                   (float)w / h,    // Aspect ratio
                   0.1f,            // Near clip plane
                   100.0f);         // Far clip plane
    glMatrixMode(GL_MODELVIEW);
}
```

**Timeline state machine — 6-stage finite state machine (Lines 85–137):**
```cpp
enum Stage { CONVEYOR_IN, PICKUP, ROTATE_PLACE, WELDING, SCAN, EXIT };

void update(float dt) {
    sceneTime += dt;
    if (sceneTime >= SCENE_DURATION)
        sceneTime -= SCENE_DURATION; // seamless loop every 120s
    updateStage();
}

void updateStage() {
    if      (sceneTime < STAGE_CONVEYOR_END) currentStage = CONVEYOR_IN;
    else if (sceneTime < STAGE_PICKUP_END)   currentStage = PICKUP;
    else if (sceneTime < STAGE_PLACE_END)    currentStage = ROTATE_PLACE;
    else if (sceneTime < STAGE_WELD_END)     currentStage = WELDING;
    else if (sceneTime < STAGE_SCAN_END)     currentStage = SCAN;
    else                                     currentStage = EXIT;
}
```

**2D HUD — switching to orthographic for screen-space overlay (Lines 1343–1400):**
```cpp
void draw(const Timeline& tl) const {
    // Switch from 3D perspective to 2D orthographic
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0, windowW, 0, windowH); // pixel-space coordinates
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST); // HUD always on top

    // Stage name — yellow text
    glColor3f(1.0f, 1.0f, 0.2f);
    drawString(15, windowH - 30, tl.getStageName());

    // Progress bar fill — width proportional to elapsed time
    int fillW = (int)(400.0f * (tl.getTime() / SCENE_DURATION));
    glColor4f(0.2f, 0.8f, 0.2f, 0.9f);
    glBegin(GL_QUADS);
        glVertex2i(10, 10); glVertex2i(10 + fillW, 10);
        glVertex2i(10 + fillW, 22); glVertex2i(10, 22);
    glEnd();

    // Restore 3D state
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}
```

**GLUT event loop — timer-driven animation (at the bottom of main.cpp):**
```cpp
// Timer callback: called ~60fps by GLUT
void timerCallback(int) {
    float now = glutGet(GLUT_ELAPSED_TIME) / 1000.0f;
    float dt  = now - gLastTime;
    gLastTime = now;
    gScene->update(dt);
    glutPostRedisplay();
    glutTimerFunc(16, timerCallback, 0); // re-register for ~60fps
}
```

### Key Points to Emphasise
| Concept | Details |
|---------|---------|
| **Perspective projection** | `gluPerspective(fov, aspect, near, far)` — frustum that mimics a camera lens |
| **View matrix** | `gluLookAt(eye, center, up)` — positions the virtual camera |
| **`glMatrixMode`** | Switching between `GL_PROJECTION` and `GL_MODELVIEW` stacks |
| **Orthographic HUD** | `gluOrtho2D` gives pixel-perfect 2D drawing over the 3D scene |
| **State machine** | 6 named stages, time-driven transitions, deterministic loop |
| **Fixed-timestep animation** | `glutTimerFunc` at 16ms (~60fps) → `dt`-based updates |

### Technologies
- `gluPerspective()` / `gluLookAt()` / `gluOrtho2D()` — GLU camera helpers
- `glMatrixMode()` — switching active matrix
- `glutTimerFunc()` — GLUT non-blocking timer for animation
- `glutBitmapCharacter()` — bitmap font rasterisation for text

---

---

## Summary Table — CG Concepts Covered

| # | Member | CG Concept | Key Class / Function |
|---|--------|------------|---------------------|
| 1 | Member 1 | **Hierarchical Transforms & Forward Kinematics** | `RoboticArm::draw()`, `getGripperTip()` |
| 2 | Member 2 | **Phong Lighting Model & Dynamic Materials** | `LightingSystem::setupLights()`, `setLight1()` |
| 3 | Member 3 | **Procedural Texture Synthesis & UV Mapping** | `TextureManager`, `drawBeltGeometry()` |
| 4 | Member 4 | **Alpha Blending & Particle Systems** | `ParticleSystem`, `drawScannerBeam()`, `drawOverheadLamps()` |
| 5 | Member 5 | **Projection, Camera & Animation State Machine** | `reshape()`, `HUD::draw()`, `Timeline` |

---

## Overall Architecture Diagram

```
main()
 ├─ glutTimerFunc(16ms) ──► timerCallback()
 │                              └─ Scene::update(dt)
 │                                    ├─ Timeline::update(dt)   [State Machine]
 │                                    ├─ RoboticArm::update()   [Joint Angles]
 │                                    ├─ ConveyorSystem::update()[Part Position]
 │                                    ├─ LightingSystem::update()[Light Intensity]
 │                                    └─ ParticleSystem::update()[Physics Step]
 │
 └─ glutDisplayFunc() ────► Scene::draw()
                               ├─ setupCamera()                 [gluLookAt]
                               ├─ LightingSystem::setupLights() [GL_LIGHTx]
                               ├─ drawFloor()                   [Texture + UV]
                               ├─ ConveyorSystem::drawBelt1/2() [Tex + Scroll UV]
                               ├─ drawShrinkWrapTunnel()        [Platform + Pusher]
                               ├─ drawTransferRamp()            [Geometry]
                               ├─ drawInputHopper/OutputBin()   [Scanner Tunnels]
                               ├─ ConveyorSystem::drawPart()    [Textured Box]
                               ├─ RoboticArm::draw()            [Hierarchical]
                               ├─ ParticleSystem::draw()        [GL_POINTS + Blend]
                               ├─ LightingSystem::drawScannerBeam() [Additive Blend]
                               ├─ LightingSystem::drawOverheadLamps()[Vol. Light]
                               └─ HUD::draw()                   [Ortho 2D Overlay]
```

---

## Presentation Tips

- **Run `./factory`** on-screen throughout — let the animation play while you explain your concept.
- **Pause with `p` key** (if implemented) or speak to the relevant stage on-screen.
- Each member should point at the code on screen **while the corresponding visual is happening** in the simulation.
- Stage timing reference for demo:

| Stage | Time | What to show |
|-------|------|--------------|
| Box on Belt 1 | 0–20s | UV scrolling, texture |
| Arm picks box | 20–45s | Hierarchical transforms |
| Arm rotates & places | 45–70s | Forward kinematics |
| Welding sparks | 70–95s | Particles, dynamic light |
| Laser scan | 95–110s | Additive blending, laser fan |
| Exit to Belt 2 | 110–120s | State machine, HUD progress |
