// HUD Fix (pengaman + diagnosis) untuk GTA SA Android v2.00 di GPU Mali (mis. Mali-G57 MC2)
// AML mod.
//
// Gejala: HUD (radar, bar darah, uang, ikon senjata) tidak tampil.
//
// Yang dilakukan mod ini:
//  1. Setiap akhir frame (setelah eglSwapBuffers) mengembalikan state GL yang paling sering
//     "tertinggal" dan membuat HUD tidak tergambar:
//       - scissor test (HUD terpotong ke area kosong)
//       - stencil test
//       - color mask (bila ada pass yang mematikan warna/alpha)
//       - depth mask
//     Hanya state itu yang disentuh, supaya tidak mengganggu pengaturan lain milik game.
//  2. Mencatat ke logcat (tag SAHudFix): GPU, versi GL, dan error GL yang muncul tiap frame
//     (maks. 20 baris, supaya log tidak penuh). Error ini membantu mencari penyebab sebenarnya.
//
// BELUM DIUJI di perangkat sungguhan. Ini bukan jaminan: bila HUD hilang karena hal lain
// (mis. flag HUD di game mati, atau bug driver Mali), file ini tidak akan memperbaikinya,
// tetapi lognya akan menunjukkan arah.
//
// Nama API AML (MYMOD, aml->GetLibHandle, aml->GetSym, aml->Hook) perlu dicocokkan dengan amlmod.h.

#include <mod/amlmod.h>
#include <GLES2/gl2.h>
#include <EGL/egl.h>
#include <android/log.h>

MYMOD(net.local.sahudfix, SA HUD Fix Mali, 1.0, Anda)

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "SAHudFix", __VA_ARGS__)

static bool gLoggedInfo = false;
static int  gErrorLines = 0;
static int  gFrame = 0;

static void LogInfoOnce()
{
    if (gLoggedInfo) return;
    gLoggedInfo = true;
    LOG("GL_VENDOR   = %s", (const char*)glGetString(GL_VENDOR));
    LOG("GL_RENDERER = %s", (const char*)glGetString(GL_RENDERER));
    LOG("GL_VERSION  = %s", (const char*)glGetString(GL_VERSION));
}

static void LogErrors()
{
    GLenum e;
    int guard = 0;
    while ((e = glGetError()) != GL_NO_ERROR && guard++ < 8) {
        if (gErrorLines < 20) {
            LOG("Frame %d: GL error 0x%04X", gFrame, (unsigned)e);
            gErrorLines++;
        }
    }
}

static void ResetRiskyState()
{
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
}

static EGLBoolean (*eglSwapBuffers_orig)(EGLDisplay, EGLSurface) = NULL;

static EGLBoolean eglSwapBuffers_hook(EGLDisplay dpy, EGLSurface surf)
{
    LogInfoOnce();
    LogErrors();                       // error yang terjadi selama frame yang baru selesai
    EGLBoolean r = eglSwapBuffers_orig(dpy, surf);
    ResetRiskyState();                 // mulai frame berikutnya dengan state yang bersih
    gFrame++;
    return r;
}

ON_MOD_PRELOAD()
{
    void* hEGL = aml->GetLibHandle("libEGL.so");
    aml->Hook((void*)aml->GetSym(hEGL, "eglSwapBuffers"),
              (void*)eglSwapBuffers_hook, (void**)&eglSwapBuffers_orig);
}
