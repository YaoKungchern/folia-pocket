#define _GNU_SOURCE
#include <stdio.h>
#include <dlfcn.h>
#include <string.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>

__attribute__((constructor)) static void shim_ctor(void){ fprintf(stderr, "[eglshim] ctor loaded\n"); }
static void *h;
static void load(void){ if(!h) h = dlopen("/lib/libmali.so.0", RTLD_NOW|RTLD_GLOBAL); }

#define DEF(ret, name, args, call) \
  ret name args { \
    static ret (*fn) args; \
    if (!fn) { load(); fn = (ret (*) args)dlsym(h, #name); } \
    if (!fn) return 0; \
    return fn call; \
  }

extern EGLDisplay eglGetPlatformDisplayEXT(EGLenum platform, void *native, const EGLint *attribs);
extern EGLDisplay eglGetPlatformDisplay(EGLenum platform, void *native, const EGLAttrib *attribs);

EGLDisplay eglGetDisplay(EGLNativeDisplayType d){
  load();
  static EGLDisplay (*fn)(EGLNativeDisplayType);
  if (!fn) fn = (EGLDisplay (*)(EGLNativeDisplayType))dlsym(h, "eglGetDisplay");
  EGLNativeDisplayType use = d; if (d != EGL_DEFAULT_DISPLAY) use = EGL_DEFAULT_DISPLAY;
  EGLDisplay r = fn ? fn(use) : 0;
  fprintf(stderr, "[eglshim] eglGetDisplay(%p) h=%p fn=%p -> %p\n", (void*)d, h, (void*)fn, (void*)r);
  return r;
}
EGLDisplay eglGetPlatformDisplayEXT(EGLenum platform, void *native, const EGLint *attribs){ (void)platform;(void)native;(void)attribs; fprintf(stderr, "[eglshim] eglGetPlatformDisplayEXT platform=0x%x native=%p\n", (unsigned)platform, native); return eglGetDisplay(EGL_DEFAULT_DISPLAY); }
EGLDisplay eglGetPlatformDisplay(EGLenum platform, void *native, const EGLAttrib *attribs){ (void)platform;(void)native;(void)attribs; fprintf(stderr, "[eglshim] eglGetPlatformDisplay platform=0x%x\n", (unsigned)platform); return eglGetDisplay(EGL_DEFAULT_DISPLAY); }
EGLBoolean eglInitialize(EGLDisplay d, EGLint *maj, EGLint *min){
  load();
  static EGLBoolean (*fn)(EGLDisplay, EGLint*, EGLint*);
  if (!fn) fn = (EGLBoolean (*)(EGLDisplay, EGLint*, EGLint*))dlsym(h, "eglInitialize");
  EGLBoolean r = fn ? fn(d, maj, min) : 0;
  static EGLint (*ge)(void);
  if (!ge) ge = (EGLint (*)(void))dlsym(h, "eglGetError");
  int e = ge ? ge() : -1;
  fprintf(stderr, "[eglshim] eglInitialize(%p) fn=%p -> %d maj=%d min=%d err=0x%x\n", (void*)d, (void*)fn, (int)r, maj ? *maj : -1, min ? *min : -1, e);
  return r;
}
DEF(EGLBoolean, eglTerminate, (EGLDisplay d), (d))
const char* eglQueryString(EGLDisplay d, EGLint n){
  load();
  static const char* (*fn)(EGLDisplay, EGLint);
  if (!fn) fn = (const char* (*)(EGLDisplay, EGLint))dlsym(h, "eglQueryString");
  const char* r = fn ? fn(d, n) : 0;
  static int cnt; if (cnt++ < 6) fprintf(stderr, "[eglshim] eglQueryString(%p, 0x%x) -> %s\n", (void*)d, n, r ? r : "(null)");
  return r;
}
DEF(EGLBoolean, eglGetConfigs, (EGLDisplay d, EGLConfig *c, EGLint n, EGLint *num), (d, c, n, num))
DEF(EGLBoolean, eglChooseConfig, (EGLDisplay d, const EGLint *a, EGLConfig *c, EGLint n, EGLint *num), (d, a, c, n, num))
DEF(EGLBoolean, eglGetConfigAttrib, (EGLDisplay d, EGLConfig c, EGLint a, EGLint *v), (d, c, a, v))
DEF(EGLSurface, eglCreateWindowSurface, (EGLDisplay d, EGLConfig c, EGLNativeWindowType w, const EGLint *a), (d, c, w, a))
DEF(EGLSurface, eglCreatePbufferSurface, (EGLDisplay d, EGLConfig c, const EGLint *a), (d, c, a))
DEF(EGLSurface, eglCreatePixmapSurface, (EGLDisplay d, EGLConfig c, EGLNativePixmapType p, const EGLint *a), (d, c, p, a))
DEF(EGLBoolean, eglDestroySurface, (EGLDisplay d, EGLSurface s), (d, s))
DEF(EGLBoolean, eglQuerySurface, (EGLDisplay d, EGLSurface s, EGLint a, EGLint *v), (d, s, a, v))
DEF(EGLBoolean, eglBindAPI, (EGLenum a), (a))
DEF(EGLenum, eglQueryAPI, (void), ())
DEF(EGLBoolean, eglWaitClient, (void), ())
DEF(EGLBoolean, eglReleaseThread, (void), ())
DEF(EGLSurface, eglCreatePbufferFromClientBuffer, (EGLDisplay d, EGLenum t, EGLClientBuffer b, EGLConfig c, const EGLint *a), (d, t, b, c, a))
DEF(EGLBoolean, eglSurfaceAttrib, (EGLDisplay d, EGLSurface s, EGLint a, EGLint v), (d, s, a, v))
DEF(EGLBoolean, eglBindTexImage, (EGLDisplay d, EGLSurface s, EGLint b), (d, s, b))
DEF(EGLBoolean, eglReleaseTexImage, (EGLDisplay d, EGLSurface s, EGLint b), (d, s, b))
DEF(EGLBoolean, eglSwapInterval, (EGLDisplay d, EGLint i), (d, i))
DEF(EGLContext, eglCreateContext, (EGLDisplay d, EGLConfig c, EGLContext s, const EGLint *a), (d, c, s, a))
DEF(EGLBoolean, eglDestroyContext, (EGLDisplay d, EGLContext c), (d, c))
DEF(EGLBoolean, eglMakeCurrent, (EGLDisplay d, EGLSurface dr, EGLSurface rd, EGLContext c), (d, dr, rd, c))
DEF(EGLContext, eglGetCurrentContext, (void), ())
DEF(EGLSurface, eglGetCurrentSurface, (EGLint r), (r))
DEF(EGLDisplay, eglGetCurrentDisplay, (void), ())
DEF(EGLBoolean, eglQueryContext, (EGLDisplay d, EGLContext c, EGLint a, EGLint *v), (d, c, a, v))
DEF(EGLBoolean, eglWaitGL, (void), ())
DEF(EGLBoolean, eglWaitNative, (EGLint e), (e))
DEF(EGLBoolean, eglSwapBuffers, (EGLDisplay d, EGLSurface s), (d, s))
DEF(EGLBoolean, eglCopyBuffers, (EGLDisplay d, EGLSurface s, EGLNativePixmapType t), (d, s, t))
DEF(EGLint, eglGetError, (void), ())

__eglMustCastToProperFunctionPointerType eglGetProcAddress(const char *n){
  static int pc; if (pc++ < 20) fprintf(stderr, "[eglshim] eglGetProcAddress(%s)\n", n ? n : "(null)");
  if(!strcmp(n,"eglGetPlatformDisplayEXT")) return (__eglMustCastToProperFunctionPointerType)eglGetPlatformDisplayEXT;
  if(!strcmp(n,"eglGetPlatformDisplay")) return (__eglMustCastToProperFunctionPointerType)eglGetPlatformDisplay;
  static void *self; static int tried; if(!tried){ tried=1; Dl_info info; if (dladdr((void*)eglGetDisplay, &info) && info.dli_fname) self = dlopen(info.dli_fname, RTLD_NOW|RTLD_LOCAL); if (!self) self = dlopen("/opt/folia-mali/libEGL.so.1", RTLD_NOW|RTLD_LOCAL); }
  if (self) { void *p = dlsym(self, n); if (p) return (__eglMustCastToProperFunctionPointerType)p; }
  load(); static __eglMustCastToProperFunctionPointerType (*f)(const char*);
  if(!f) f = dlsym(h, "eglGetProcAddress");
  return f ? f(n) : 0;
}




