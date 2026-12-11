// header files
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// OpenGL Related Files
#include <gl/GL.h>
#include <gl/glu.h>
#include "OGL.h"

// Link With OpenGL Import Library
#pragma comment(lib, "Opengl32.lib")
#pragma comment(lib, "GLU32.lib")

// Macros
#define WIN_WIDTH 800
#define WIN_HEIGHT 600
#define PI 3.14159265359f

// Total duration ~120 seconds (2 minutes)
// 0s  - 60s  : 6 letters enter ONE BY ONE (~10s each)
// 60s - 115s : 3 fighter planes fly along curve -> middle horizontal -> curve out
// 60s - 120s : Each letter's strokes blend from Grey to Tricolor as planes pass over it
#define LETTER_ENTRY_DURATION 10.0f
#define LETTERS_PHASE_END     60.0f
#define PLANES_START_TIME     60.0f
#define PLANES_END_TIME       115.0f
#define FADE_DURATION         3.5f

// Global Function Declarations
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

// Global Variable Declarations
HWND ghwnd = NULL;
HDC ghdc = NULL;
HGLRC ghrc = NULL;
BOOL bFullscreen = FALSE;
DWORD dwStyle;
WINDOWPLACEMENT wpPrev;
FILE* gpFile = NULL;
BOOL bActiveWindow = FALSE;
BOOL bEscapeKeyPressed = FALSE;

// High-resolution timer for real-time pacing (~2 minutes)
static LARGE_INTEGER gFreq;
static LARGE_INTEGER gStartCounter;
static BOOL gTimerInitialized = FALSE;
static float gElapsedSec = 0.0f;

// Final X/Y positions of B, H, A, R, A, T
static const float gTargetX[6] = { -0.82f, -0.49f, -0.16f, 0.17f, 0.50f, 0.82f };
static const float gTargetY[6] = { 0.00f,  0.00f,  0.00f, 0.00f, 0.00f, 0.00f };

// Off-screen start X/Y positions:
// 0: B (Left -> Center)
// 1: H (Top-Left -> Center)
// 2: A (Bottom-Left -> Center)
// 3: R (Top-Right -> Center)
// 4: A (Bottom-Right -> Center)
// 5: T (Right -> Center)
static const float gStartX[6] = { -3.4f, -3.2f, -3.2f,  3.2f,  3.2f,  3.4f };
static const float gStartY[6] = { 0.0f,  2.4f, -2.4f,  2.4f, -2.4f,  0.0f };

// Current letter state
static float gLetterX[6];
static float gLetterY[6];
static float gTricolorBlend[6]; // 0.0 = Grey, 1.0 = Tricolor

// Plane path parameter (0.0 to 1.0 across flight)
static float gPlaneProgress = 0.0f;
static BOOL  gShowPlanes = FALSE;

static float clamp01(float v)
{
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

static float lerpFloat(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float smoothstep01(float t)
{
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

// Helper: Set vertex color blended between Grey and Tricolor based on Y height
// yLocal in [-0.18, +0.18]: top >= +0.06 is Orange, middle is White, bottom <= -0.06 is Green
static void SetLetterStrokeColor(float yLocal, float blend)
{
    float greyR = 0.55f, greyG = 0.55f, greyB = 0.55f;
    float triR, triG, triB;

    if (yLocal >= 0.06f)
    {
        // Saffron / Orange
        triR = 1.0f;
        triG = 0.5f;
        triB = 0.0f;
    }
    else if (yLocal <= -0.06f)
    {
        // Green
        triR = 0.2f;
        triG = 1.0f;
        triB = 0.2f;
    }
    else
    {
        // White
        triR = 1.0f;
        triG = 1.0f;
        triB = 1.0f;
    }

    float r = lerpFloat(greyR, triR, blend);
    float g = lerpFloat(greyG, triG, blend);
    float b = lerpFloat(greyB, triB, blend);

    glColor4f(r, g, b, 1.0f);
}

static void EmitQuadWithBlend(float x1, float y1, float z1,
    float x2, float y2, float z2,
    float x3, float y3, float z3,
    float x4, float y4, float z4,
    float blend)
{
    SetLetterStrokeColor(y1, blend);
    glVertex3f(x1, y1, z1);

    SetLetterStrokeColor(y2, blend);
    glVertex3f(x2, y2, z2);

    SetLetterStrokeColor(y3, blend);
    glVertex3f(x3, y3, z3);

    SetLetterStrokeColor(y4, blend);
    glVertex3f(x4, y4, z4);
}

// Draw only the actual letter strokes (no background square) with Grey -> Tricolor blend
static void DrawLetterB(float blend)
{
    glBegin(GL_QUADS);
    // Left vertical bar
    EmitQuadWithBlend(-0.11f, 0.18f, 0.0f,
        -0.11f, -0.18f, 0.0f,
        -0.06f, -0.18f, 0.0f,
        -0.06f, 0.18f, 0.0f, blend);

    // Top bar
    EmitQuadWithBlend(-0.06f, 0.18f, 0.0f,
        -0.06f, 0.13f, 0.0f,
        0.08f, 0.13f, 0.0f,
        0.08f, 0.18f, 0.0f, blend);

    // Top right vertical
    EmitQuadWithBlend(0.05f, 0.13f, 0.0f,
        0.05f, 0.02f, 0.0f,
        0.10f, 0.02f, 0.0f,
        0.10f, 0.13f, 0.0f, blend);

    // Middle bar
    EmitQuadWithBlend(-0.06f, 0.025f, 0.0f,
        -0.06f, -0.025f, 0.0f,
        0.08f, -0.025f, 0.0f,
        0.08f, 0.025f, 0.0f, blend);

    // Bottom right vertical
    EmitQuadWithBlend(0.05f, -0.025f, 0.0f,
        0.05f, -0.13f, 0.0f,
        0.10f, -0.13f, 0.0f,
        0.10f, -0.025f, 0.0f, blend);

    // Bottom bar
    EmitQuadWithBlend(-0.06f, -0.13f, 0.0f,
        -0.06f, -0.18f, 0.0f,
        0.08f, -0.18f, 0.0f,
        0.08f, -0.13f, 0.0f, blend);
    glEnd();
}

static void DrawLetterH(float blend)
{
    glBegin(GL_QUADS);
    // Left vertical
    EmitQuadWithBlend(-0.10f, 0.18f, 0.0f,
        -0.10f, -0.18f, 0.0f,
        -0.05f, -0.18f, 0.0f,
        -0.05f, 0.18f, 0.0f, blend);

    // Right vertical
    EmitQuadWithBlend(0.05f, 0.18f, 0.0f,
        0.05f, -0.18f, 0.0f,
        0.10f, -0.18f, 0.0f,
        0.10f, 0.18f, 0.0f, blend);

    // Middle crossbar
    EmitQuadWithBlend(-0.05f, 0.025f, 0.0f,
        -0.05f, -0.025f, 0.0f,
        0.05f, -0.025f, 0.0f,
        0.05f, 0.025f, 0.0f, blend);
    glEnd();
}

static void DrawLetterA(float blend)
{
    glBegin(GL_QUADS);
    // Left slanted leg
    EmitQuadWithBlend(-0.025f, 0.18f, 0.0f,
        -0.110f, -0.18f, 0.0f,
        -0.060f, -0.18f, 0.0f,
        0.015f, 0.18f, 0.0f, blend);

    // Right slanted leg
    EmitQuadWithBlend(-0.015f, 0.18f, 0.0f,
        0.060f, -0.18f, 0.0f,
        0.110f, -0.18f, 0.0f,
        0.025f, 0.18f, 0.0f, blend);

    // Crossbar
    EmitQuadWithBlend(-0.055f, 0.01f, 0.0f,
        -0.065f, -0.04f, 0.0f,
        0.065f, -0.04f, 0.0f,
        0.055f, 0.01f, 0.0f, blend);
    glEnd();
}

static void DrawLetterR(float blend)
{
    glBegin(GL_QUADS);
    // Left vertical
    EmitQuadWithBlend(-0.10f, 0.18f, 0.0f,
        -0.10f, -0.18f, 0.0f,
        -0.05f, -0.18f, 0.0f,
        -0.05f, 0.18f, 0.0f, blend);

    // Top bar
    EmitQuadWithBlend(-0.05f, 0.18f, 0.0f,
        -0.05f, 0.13f, 0.0f,
        0.09f, 0.13f, 0.0f,
        0.09f, 0.18f, 0.0f, blend);

    // Upper right bar
    EmitQuadWithBlend(0.04f, 0.13f, 0.0f,
        0.04f, 0.01f, 0.0f,
        0.09f, 0.01f, 0.0f,
        0.09f, 0.13f, 0.0f, blend);

    // Middle bar
    EmitQuadWithBlend(-0.05f, 0.05f, 0.0f,
        -0.05f, 0.00f, 0.0f,
        0.09f, 0.00f, 0.0f,
        0.09f, 0.05f, 0.0f, blend);

    // Diagonal leg
    EmitQuadWithBlend(-0.01f, 0.01f, 0.0f,
        0.05f, -0.18f, 0.0f,
        0.11f, -0.18f, 0.0f,
        0.04f, 0.01f, 0.0f, blend);
    glEnd();
}

static void DrawLetterT(float blend)
{
    glBegin(GL_QUADS);
    // Top bar
    EmitQuadWithBlend(-0.11f, 0.18f, 0.0f,
        -0.11f, 0.13f, 0.0f,
        0.11f, 0.13f, 0.0f,
        0.11f, 0.18f, 0.0f, blend);

    // Vertical stem
    EmitQuadWithBlend(-0.025f, 0.13f, 0.0f,
        -0.025f, -0.18f, 0.0f,
        0.025f, -0.18f, 0.0f,
        0.025f, 0.13f, 0.0f, blend);
    glEnd();
}

static void DrawLetterStrokes(int idx, float blend)
{
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    switch (idx)
    {
    case 0: DrawLetterB(blend); break;
    case 1: DrawLetterH(blend); break;
    case 2: DrawLetterA(blend); break;
    case 3: DrawLetterR(blend); break;
    case 4: DrawLetterA(blend); break;
    case 5: DrawLetterT(blend); break;
    default: break;
    }

    glDisable(GL_BLEND);
}

// Circular IAF Insignia (Concentric Orange, White, Green)
static void DrawIAFInsignia(float cx, float cy, float radius)
{
    int segments = 24;
    const float colors[3][3] = {
        { 1.0f, 0.5f, 0.0f }, // Orange
        { 1.0f, 1.0f, 1.0f }, // White
        { 0.2f, 1.0f, 0.2f }  // Green
    };
    const float scales[3] = { 1.0f, 0.68f, 0.36f };

    for (int ring = 0; ring < 3; ring++)
    {
        float r = radius * scales[ring];
        glColor3f(colors[ring][0], colors[ring][1], colors[ring][2]);
        glBegin(GL_TRIANGLE_FAN);
        glVertex3f(cx, cy, 0.02f);
        for (int i = 0; i <= segments; i++)
        {
            float angle = 2.0f * PI * (float)i / (float)segments;
            glVertex3f(cx + r * cosf(angle), cy + r * sinf(angle), 0.02f);
        }
        glEnd();
    }
}

// Fighter Plane: Metallic bluish-grey body + IAF circular insignia + tail flame
// flameType: 0 = Orange (Top), 1 = White (Middle), 2 = Green (Bottom)
static void DrawFighterPlane(float x, float y, float angleDeg, int flameType)
{
    glPushMatrix();
    glTranslatef(x, y, 0.05f);
    glRotatef(angleDeg, 0.0f, 0.0f, 1.0f);

    // Metallic bluish-grey fuselage & swept wings
    glColor3f(0.42f, 0.52f, 0.65f);
    glBegin(GL_TRIANGLES);
    glVertex3f(0.16f, 0.00f, 0.0f);
    glVertex3f(-0.12f, 0.04f, 0.0f);
    glVertex3f(-0.12f, -0.04f, 0.0f);

    glVertex3f(0.04f, 0.02f, 0.0f);
    glVertex3f(-0.08f, 0.13f, 0.0f);
    glVertex3f(-0.09f, -0.13f, 0.0f);

    glVertex3f(0.04f, -0.02f, 0.0f);
    glVertex3f(-0.09f, -0.13f, 0.0f);
    glVertex3f(0.04f, 0.02f, 0.0f);
    glEnd();

    // Canopy highlight
    glColor3f(0.65f, 0.76f, 0.88f);
    glBegin(GL_TRIANGLES);
    glVertex3f(0.08f, 0.00f, 0.01f);
    glVertex3f(0.01f, 0.02f, 0.01f);
    glVertex3f(0.01f, -0.02f, 0.01f);
    glEnd();

    // IAF circular insignia
    DrawIAFInsignia(-0.02f, 0.0f, 0.024f);

    // Tail flame
    if (flameType == 0)
        glColor3f(1.0f, 0.5f, 0.0f);
    else if (flameType == 1)
        glColor3f(1.0f, 1.0f, 1.0f);
    else
        glColor3f(0.2f, 1.0f, 0.2f);

    glBegin(GL_TRIANGLES);
    glVertex3f(-0.12f, 0.025f, 0.0f);
    glVertex3f(-0.12f, -0.025f, 0.0f);
    glVertex3f(-0.24f, 0.00f, 0.0f);
    glEnd();

    glPopMatrix();
}

// Compute plane position & tilt angle along its assigned path
// planeIdx: 0 = Top, 1 = Middle, 2 = Bottom
static void GetPlanePose(int planeIdx, float t, float* outX, float* outY, float* outAngleDeg)
{
    t = clamp01(t);
    float x = -1.75f + t * 3.50f;
    float y = 0.0f;
    float angle = 0.0f;

    if (planeIdx == 1)
    {
        y = 0.0f;
        angle = 0.0f;
    }
    else
    {
        float sign = (planeIdx == 0) ? 1.0f : -1.0f; // +1 Top, -1 Bottom

        if (t < 0.25f)
        {
            float u = (0.25f - t) / 0.25f;
            y = sign * 0.90f * (u * u);
            angle = -sign * 35.0f * u;
        }
        else if (t <= 0.78f)
        {
            y = 0.0f;
            angle = 0.0f;
        }
        else
        {
            float u = (t - 0.78f) / 0.22f;
            y = sign * 0.90f * (u * u);
            angle = sign * 35.0f * u;
        }
    }

    *outX = x;
    *outY = y;
    *outAngleDeg = angle;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpszCmdLine, int iCmdShow)
{
    int Initialize(void);
    void render(void);
    void update(void);
    void Uninitialize(void);

    WNDCLASSEX wndclass;
    HWND hwnd = NULL;
    MSG msg;
    TCHAR szAppName[] = TEXT("DYNAMIC_BHARAT");
    BOOL bDone = FALSE;

    gpFile = fopen("Log.txt", "w");
    if (gpFile == NULL)
    {
        MessageBox(NULL, TEXT("LogFile creation failed"), TEXT("Error"), MB_OK);
        exit(0);
    }
    fprintf(gpFile, "AK : Program Started Successfully\n");

    wndclass.cbSize = sizeof(WNDCLASSEX);
    wndclass.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wndclass.cbClsExtra = 0;
    wndclass.cbWndExtra = 0;
    wndclass.lpfnWndProc = WndProc;
    wndclass.hInstance = hInstance;
    wndclass.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wndclass.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(MYICON));
    wndclass.hCursor = LoadCursor(NULL, IDC_ARROW);
    wndclass.lpszClassName = szAppName;
    wndclass.lpszMenuName = NULL;
    wndclass.hIconSm = LoadIcon(hInstance, MAKEINTRESOURCE(MYICON));

    RegisterClassEx(&wndclass);

    int screenWIDTH = GetSystemMetrics(SM_CXSCREEN);
    int screenHEIGHT = GetSystemMetrics(SM_CYSCREEN);

    hwnd = CreateWindowEx(
        WS_EX_APPWINDOW,
        szAppName,
        TEXT("Dynamic BHARAT - Aniket M Kewat"),
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_CLIPSIBLINGS | WS_VISIBLE,
        screenWIDTH / 2 - WIN_WIDTH / 2,
        screenHEIGHT / 2 - WIN_HEIGHT / 2,
        WIN_WIDTH,
        WIN_HEIGHT,
        NULL,
        NULL,
        hInstance,
        NULL);

    ghwnd = hwnd;

    int iResult = Initialize();
    if (iResult != 0)
    {
        fprintf(gpFile, "AK : WinMain() : Initialize() Failed (%d)\n", iResult);
        DestroyWindow(hwnd);
        hwnd = NULL;
        return 0;
    }
    fprintf(gpFile, "AK : WinMain() : Initialize() Succeeded\n");

    ShowWindow(hwnd, iCmdShow);
    UpdateWindow(hwnd);
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);

    while (bDone == FALSE)
    {
        if (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                bDone = TRUE;
            else
            {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
        }
        else
        {
            if (bActiveWindow == TRUE)
            {
                if (bEscapeKeyPressed == TRUE)
                    bDone = TRUE;

                update();
                render();
            }
        }
    }

    Uninitialize();
    return ((int)msg.wParam);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT imsg, WPARAM wparam, LPARAM lparam)
{
    void resize(int, int);
    void toggleFullscreen(void);

    switch (imsg)
    {
    case WM_CREATE:
        memset(&wpPrev, 0, sizeof(WINDOWPLACEMENT));
        wpPrev.length = sizeof(WINDOWPLACEMENT);
        break;

    case WM_SETFOCUS:
        bActiveWindow = TRUE;
        break;

    case WM_KILLFOCUS:
        bActiveWindow = FALSE;
        break;

    case WM_SIZE:
        resize(LOWORD(lparam), HIWORD(lparam));
        break;

    case WM_KEYDOWN:
        switch (wparam)
        {
        case VK_ESCAPE:
            bEscapeKeyPressed = TRUE;
            break;
        default:
            break;
        }
        break;

    case WM_CHAR:
        switch (wparam)
        {
        case 'F':
        case 'f':
            if (bFullscreen == FALSE)
            {
                toggleFullscreen();
                bFullscreen = TRUE;
            }
            else
            {
                toggleFullscreen();
                bFullscreen = FALSE;
            }
            break;
        default:
            break;
        }
        break;

    case WM_CLOSE:
        DestroyWindow(hwnd);
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        break;

    default:
        break;
    }

    return (DefWindowProc(hwnd, imsg, wparam, lparam));
}

void toggleFullscreen(void)
{
    MONITORINFO mi;

    if (bFullscreen == FALSE)
    {
        dwStyle = GetWindowLong(ghwnd, GWL_STYLE);
        if (dwStyle & WS_OVERLAPPEDWINDOW)
        {
            memset(&mi, 0, sizeof(MONITORINFO));
            mi.cbSize = sizeof(MONITORINFO);
            if (GetWindowPlacement(ghwnd, &wpPrev) &&
                GetMonitorInfo(MonitorFromWindow(ghwnd, MONITORINFOF_PRIMARY), &mi))
            {
                SetWindowLong(ghwnd, GWL_STYLE, dwStyle & ~WS_OVERLAPPEDWINDOW);
                SetWindowPos(
                    ghwnd,
                    HWND_TOP,
                    mi.rcMonitor.left,
                    mi.rcMonitor.top,
                    mi.rcMonitor.right - mi.rcMonitor.left,
                    mi.rcMonitor.bottom - mi.rcMonitor.top,
                    SWP_NOZORDER | SWP_FRAMECHANGED);
            }
        }
        ShowCursor(FALSE);
    }
    else
    {
        SetWindowLong(ghwnd, GWL_STYLE, dwStyle | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(ghwnd, &wpPrev);
        SetWindowPos(
            ghwnd,
            HWND_TOP,
            0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_NOZORDER | SWP_FRAMECHANGED);
        ShowCursor(TRUE);
    }
}

int Initialize(void)
{
    void resize(int, int);

    PIXELFORMATDESCRIPTOR pfd;
    int iPixelFormatIndex;

    memset(&pfd, 0, sizeof(PIXELFORMATDESCRIPTOR));
    pfd.nSize = sizeof(PIXELFORMATDESCRIPTOR);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cRedBits = 8;
    pfd.cGreenBits = 8;
    pfd.cBlueBits = 8;
    pfd.cAlphaBits = 8;
    pfd.cDepthBits = 32;

    ghdc = GetDC(ghwnd);
    if (ghdc == NULL)
        return -1;

    iPixelFormatIndex = ChoosePixelFormat(ghdc, &pfd);
    if (iPixelFormatIndex == 0)
        return -2;

    if (SetPixelFormat(ghdc, iPixelFormatIndex, &pfd) == FALSE)
        return -3;

    ghrc = wglCreateContext(ghdc);
    if (ghrc == NULL)
        return -4;

    if (wglMakeCurrent(ghdc, ghrc) == FALSE)
        return -5;

    glShadeModel(GL_SMOOTH);
    glClearDepth(1.0f);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glHint(GL_PERSPECTIVE_CORRECTION_HINT, GL_NICEST);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    for (int i = 0; i < 6; i++)
    {
        gLetterX[i] = gStartX[i];
        gLetterY[i] = gStartY[i];
        gTricolorBlend[i] = 0.0f;
    }

    QueryPerformanceFrequency(&gFreq);
    QueryPerformanceCounter(&gStartCounter);
    gTimerInitialized = TRUE;

    resize(WIN_WIDTH, WIN_HEIGHT);
    return 0;
}

void resize(int Width, int Height)
{
    if (Height <= 0)
        Height = 1;

    glViewport(0, 0, (GLsizei)Width, (GLsizei)Height);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45.0f, (GLfloat)Width / (GLfloat)Height, 0.1f, 100.0f);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

void update(void)
{
    if (!gTimerInitialized)
        return;

    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    gElapsedSec = (float)(now.QuadPart - gStartCounter.QuadPart) / (float)gFreq.QuadPart;

    // 1. Letters enter ONE BY ONE slowly (~10s per letter -> 60s total)
    for (int i = 0; i < 6; i++)
    {
        float letterStart = i * LETTER_ENTRY_DURATION;
        float t = smoothstep01((gElapsedSec - letterStart) / LETTER_ENTRY_DURATION);
        gLetterX[i] = lerpFloat(gStartX[i], gTargetX[i], t);
        gLetterY[i] = lerpFloat(gStartY[i], gTargetY[i], t);
    }

    // 2. Planes fly from 60s to 115s
    if (gElapsedSec >= PLANES_START_TIME)
    {
        gShowPlanes = TRUE;
        gPlaneProgress = clamp01((gElapsedSec - PLANES_START_TIME) / (PLANES_END_TIME - PLANES_START_TIME));
    }
    else
    {
        gShowPlanes = FALSE;
        gPlaneProgress = 0.0f;
    }

    // 3. As planes pass over each letter, only that letter's strokes blend from Grey to Tricolor
    float planeX, planeY, planeAng;
    GetPlanePose(1, gPlaneProgress, &planeX, &planeY, &planeAng);
    (void)planeY;
    (void)planeAng;

    for (int i = 0; i < 6; i++)
    {
        if (gShowPlanes && planeX >= gTargetX[i] - 0.08f)
        {
            float passTime = (gPlaneProgress - ((gTargetX[i] + 1.75f) / 3.50f)) * (PLANES_END_TIME - PLANES_START_TIME);
            if (passTime < 0.0f) passTime = 0.0f;
            float targetBlend = smoothstep01(passTime / FADE_DURATION);
            if (targetBlend > gTricolorBlend[i])
                gTricolorBlend[i] = targetBlend;
        }
    }
}

void render(void)
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef(0.0f, 0.0f, -2.6f);

    // Draw B H A R A T letters (only strokes/lines blend Grey -> Tricolor)
    for (int i = 0; i < 6; i++)
    {
        glPushMatrix();
        glTranslatef(gLetterX[i], gLetterY[i], 0.0f);
        DrawLetterStrokes(i, gTricolorBlend[i]);
        glPopMatrix();
    }

    // Draw 3 Fighter Planes
    if (gShowPlanes)
    {
        float px, py, pAng;

        // Top plane (Orange flame)
        GetPlanePose(0, gPlaneProgress, &px, &py, &pAng);
        DrawFighterPlane(px, py, pAng, 0);

        // Middle plane (White flame)
        GetPlanePose(1, gPlaneProgress, &px, &py, &pAng);
        DrawFighterPlane(px, py, pAng, 1);

        // Bottom plane (Green flame)
        GetPlanePose(2, gPlaneProgress, &px, &py, &pAng);
        DrawFighterPlane(px, py, pAng, 2);
    }

    SwapBuffers(ghdc);
}

void Uninitialize(void)
{
    if (bFullscreen == TRUE)
    {
        toggleFullscreen();
        bFullscreen = FALSE;
    }

    if (wglGetCurrentContext() == ghrc)
    {
        wglMakeCurrent(NULL, NULL);
    }

    if (ghrc)
    {
        wglDeleteContext(ghrc);
        ghrc = NULL;
    }

    if (ghdc)
    {
        ReleaseDC(ghwnd, ghdc);
        ghdc = NULL;
    }

    if (ghwnd)
    {
        DestroyWindow(ghwnd);
        ghwnd = NULL;
    }

    if (gpFile)
    {
        fprintf(gpFile, "Program Terminated Successfully\n");
        fclose(gpFile);
        gpFile = NULL;
    }
}



