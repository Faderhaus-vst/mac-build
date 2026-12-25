#pragma once

// OpenGL-Kontext ohne Fenster über CGL (macOS), mit derselben Schnittstelle wie die EGL-Fassung für Linux.
// Ein Kontext gehört dem Thread, der create() ruft. Gezeichnet wird nur in Framebuffer.
// macOS kennt nur 2.1 (alte Shader, GLSL 1.20) oder Core bis 4.1. FH_GL_LEGACY: 2.1, sonst Core.

#ifndef GL_SILENCE_DEPRECATION
 #define GL_SILENCE_DEPRECATION 1
#endif
#include <juce_opengl/juce_opengl.h>   // muss vor Apples OpenGL-Dateien stehen
#include <OpenGL/CGLCurrent.h>
#include <OpenGL/CGLTypes.h>
#include <OpenGL/OpenGL.h>
#include <cstdlib>

namespace   // je Quelldatei eigen: FH Viewer nutzt beide Fassungen in einem Programm
{
struct EglContext
{
    CGLContextObj context = nullptr;

    struct Version { int major, minor; bool core; };

    /** nullptr = ok, sonst Fehlertext. Die Liste der Versionen zählt hier nicht (siehe oben). */
    const char* create (const Version*, int, bool = false)
    {
        destroy();
       #ifdef FH_GL_LEGACY
        const CGLOpenGLProfile profiles[] = { kCGLOGLPVersion_Legacy };
        const bool software = true;
       #else
        const CGLOpenGLProfile profiles[] = { kCGLOGLPVersion_GL4_Core, kCGLOGLPVersion_GL3_Core };
        // Ohne Grafikkarte (virtuelle Rechner) dauert ein Bild der Szenen eine halbe Minute und die DAW hinge beim Schließen:
        // dann lieber eine Meldung. Für die Prüfungen auf dem Bau-Rechner lässt sich das umgehen.
        const bool software = std::getenv ("FHVIS_ALLOW_SOFTWARE_GL") != nullptr;
       #endif
        for (auto profile : profiles)
            for (int accelerated = 1; accelerated >= (software ? 0 : 1) && context == nullptr; --accelerated)   // zuletzt auch ohne Grafikkarte
            {
                CGLPixelFormatAttribute attributes[12];
                int n = 0;
                attributes[n++] = kCGLPFAOpenGLProfile;  attributes[n++] = (CGLPixelFormatAttribute) profile;
                attributes[n++] = kCGLPFAColorSize;      attributes[n++] = (CGLPixelFormatAttribute) 24;
                attributes[n++] = kCGLPFAAlphaSize;      attributes[n++] = (CGLPixelFormatAttribute) 8;
                attributes[n++] = kCGLPFAAllowOfflineRenderers;
                if (accelerated)
                    attributes[n++] = kCGLPFAAccelerated;
                attributes[n] = (CGLPixelFormatAttribute) 0;

                CGLPixelFormatObj format = nullptr;
                GLint count = 0;
                if (CGLChoosePixelFormat (attributes, &format, &count) != kCGLNoError || format == nullptr)
                    continue;
                CGLCreateContext (format, nullptr, &context);
                CGLDestroyPixelFormat (format);
            }
        if (context == nullptr)
            return "The graphics driver does not offer the required OpenGL version";
        if (! makeCurrent())
        {
            destroy();
            return "CGLSetCurrentContext failed";
        }
        return nullptr;
    }

    bool isValid() const       { return context != nullptr; }
    bool makeCurrent() const   { return context != nullptr && CGLSetCurrentContext (context) == kCGLNoError; }

    void destroy()
    {
        if (context == nullptr)
            return;
        if (CGLGetCurrentContext() == context)
            CGLSetCurrentContext (nullptr);
        CGLDestroyContext (context);
        context = nullptr;
    }
};
}
