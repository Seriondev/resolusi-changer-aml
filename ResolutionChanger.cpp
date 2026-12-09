// ResolutionChanger - AML mod untuk GTA SA / SAMP Android
// Mengubah resolusi RENDER game (buffer surface), layar HP tetap native.
// Config: Android/data/<package>/files/ResolutionChanger.ini
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <android/native_window.h>
#include <android/input.h>
#include <EGL/egl.h>
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <string>

MYMOD(net.vizko.resolutionchanger, ResolutionChanger, 1.0, Vizko Vico)

static int g_enabled = 1;
static int g_w = 1280;
static int g_h = 720;
static int g_scaleTouch = 1;
static int g_nativeW = 0;
static int g_nativeH = 0;
static std::string g_dir;

static void Log(const char* msg)
{
    logger->Info("%s", msg);
    FILE* f = fopen((g_dir + "ResolutionChanger.log").c_str(), "a");
    if (f) { fprintf(f, "%s\n", msg); fclose(f); }
}

static void LoadConfig()
{
    char cmd[256] = {0};
    FILE* c = fopen("/proc/self/cmdline", "r");
    if (c) { fread(cmd, 1, 255, c); fclose(c); }
    g_dir = std::string("/storage/emulated/0/Android/data/") + cmd + "/files/";
    std::string path = g_dir + "ResolutionChanger.ini";

    FILE* f = fopen(path.c_str(), "r");
    if (!f)
    {
        f = fopen(path.c_str(), "w");
        if (f)
        {
            fprintf(f, "; ResolutionChanger by Vizko Vico\n");
            fprintf(f, "; width/height = resolusi render game. Isi 0 untuk resolusi native.\n");
            fprintf(f, "; scale_touch = 1 supaya sentuhan disesuaikan dengan resolusi baru.\n");
            fprintf(f, "enabled=1\nwidth=1280\nheight=720\nscale_touch=1\n");
            fclose(f);
        }
        return;
    }
    char line[128];
    while (fgets(line, sizeof(line), f))
    {
        char key[32]; int val;
        if (line[0] == ';' || line[0] == '#') continue;
        if (sscanf(line, "%31[^=]=%d", key, &val) == 2)
        {
            if (!strcmp(key, "enabled")) g_enabled = val;
            else if (!strcmp(key, "width")) g_w = val;
            else if (!strcmp(key, "height")) g_h = val;
            else if (!strcmp(key, "scale_touch")) g_scaleTouch = val;
        }
    }
    fclose(f);
    if (g_w <= 0 || g_h <= 0) g_enabled = 0;
}

static void RememberNative(ANativeWindow* w)
{
    if (!w) return;
    int nw = ANativeWindow_getWidth(w);
    int nh = ANativeWindow_getHeight(w);
    if (nw > 0 && nh > 0 && (nw != g_w || nh != g_h)) { g_nativeW = nw; g_nativeH = nh; }
}

// ---- hooks ----
static int32_t (*orig_setBuffersGeometry)(ANativeWindow*, int32_t, int32_t, int32_t);
static int32_t hook_setBuffersGeometry(ANativeWindow* w, int32_t width, int32_t height, int32_t fmt)
{
    if (g_enabled)
    {
        RememberNative(w);
        return orig_setBuffersGeometry(w, g_w, g_h, fmt);
    }
    return orig_setBuffersGeometry(w, width, height, fmt);
}

static EGLSurface (*orig_eglCreateWindowSurface)(EGLDisplay, EGLConfig, EGLNativeWindowType, const EGLint*);
static EGLSurface hook_eglCreateWindowSurface(EGLDisplay d, EGLConfig c, EGLNativeWindowType win, const EGLint* a)
{
    if (g_enabled && win)
    {
        RememberNative((ANativeWindow*)win);
        orig_setBuffersGeometry((ANativeWindow*)win, g_w, g_h, 0);
    }
    return orig_eglCreateWindowSurface(d, c, win, a);
}

static EGLBoolean (*orig_eglQuerySurface)(EGLDisplay, EGLSurface, EGLint, EGLint*);
static EGLBoolean hook_eglQuerySurface(EGLDisplay d, EGLSurface s, EGLint attr, EGLint* v)
{
    EGLBoolean r = orig_eglQuerySurface(d, s, attr, v);
    if (g_enabled && r && v)
    {
        if (attr == EGL_WIDTH) *v = g_w;
        else if (attr == EGL_HEIGHT) *v = g_h;
    }
    return r;
}

static float (*orig_getX)(const AInputEvent*, size_t);
static float hook_getX(const AInputEvent* e, size_t i)
{
    float x = orig_getX(e, i);
    if (g_enabled && g_scaleTouch && g_nativeW > 0) x = x * (float)g_w / (float)g_nativeW;
    return x;
}

static float (*orig_getY)(const AInputEvent*, size_t);
static float hook_getY(const AInputEvent* e, size_t i)
{
    float y = orig_getY(e, i);
    if (g_enabled && g_scaleTouch && g_nativeH > 0) y = y * (float)g_h / (float)g_nativeH;
    return y;
}

extern "C" void OnModPreLoad()
{
    logger->SetTag("ResolutionChanger");
    LoadConfig();
    if (!g_enabled) { Log("ResolutionChanger: nonaktif"); return; }

    void* hAndroid = dlopen("libandroid.so", RTLD_NOW);
    void* hEGL = dlopen("libEGL.so", RTLD_NOW);
    if (!hAndroid || !hEGL) { Log("gagal dlopen libandroid/libEGL"); return; }

    void* a = dlsym(hAndroid, "ANativeWindow_setBuffersGeometry");
    void* b = dlsym(hEGL, "eglCreateWindowSurface");
    void* c = dlsym(hEGL, "eglQuerySurface");
    void* d = dlsym(hAndroid, "AMotionEvent_getX");
    void* e = dlsym(hAndroid, "AMotionEvent_getY");

    if (a) aml->Hook(a, (void*)hook_setBuffersGeometry, (void**)&orig_setBuffersGeometry);
    if (b) aml->Hook(b, (void*)hook_eglCreateWindowSurface, (void**)&orig_eglCreateWindowSurface);
    if (c) aml->Hook(c, (void*)hook_eglQuerySurface, (void**)&orig_eglQuerySurface);
    if (d) aml->Hook(d, (void*)hook_getX, (void**)&orig_getX);
    if (e) aml->Hook(e, (void*)hook_getY, (void**)&orig_getY);

    char buf[128];
    snprintf(buf, sizeof(buf), "ResolutionChanger aktif: %dx%d (hook: %d%d%d%d%d)",
             g_w, g_h, a != 0, b != 0, c != 0, d != 0, e != 0);
    Log(buf);
}
