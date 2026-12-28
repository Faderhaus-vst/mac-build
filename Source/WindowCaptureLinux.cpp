#include "Platform.h"

#if JUCE_LINUX

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <dlfcn.h>

// Bild eines Fensters: Xlib erst zur Laufzeit laden (wie JUCE), damit die Datei auf jeder Distribution startet
namespace Platform
{
    namespace
    {
        struct X
        {
            void* lib = dlopen ("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
            template <typename Fn> Fn* get (Fn&, const char* name) const { return lib != nullptr ? reinterpret_cast<Fn*> (dlsym (lib, name)) : nullptr; }
            ~X() { if (lib != nullptr) dlclose (lib); }
        };
    }

    juce::Image captureWindow (void* handle)
    {
        const X x;
        const auto open = x.get (XOpenDisplay, "XOpenDisplay");
        const auto close = x.get (XCloseDisplay, "XCloseDisplay");
        const auto attributes = x.get (XGetWindowAttributes, "XGetWindowAttributes");
        const auto grab = x.get (XGetImage, "XGetImage");
        const auto translate = x.get (XTranslateCoordinates, "XTranslateCoordinates");
        const auto onError = x.get (XSetErrorHandler, "XSetErrorHandler");
        if (! (open && close && attributes && grab && translate && onError))
            return {};
        auto* display = open (nullptr);
        if (display == nullptr)
            return {};

        // Ragt das Fenster über den Bildschirm hinaus, meldet X einen Fehler - der darf den Prozess nicht beenden
        const auto oldHandler = onError ([] (::Display*, XErrorEvent*) { return 0; });
        juce::Image img;
        const auto window = (::Window) (juce::pointer_sized_uint) handle;
        XWindowAttributes a {};
        if (attributes (display, window, &a) != 0 && a.map_state == IsViewable)
        {
            int sx = 0, sy = 0;
            ::Window child {};
            translate (display, window, a.root, 0, 0, &sx, &sy, &child);
            const auto visible = juce::Rectangle<int> (sx, sy, a.width, a.height).getIntersection ({ 0, 0, WidthOfScreen (a.screen), HeightOfScreen (a.screen) }).translated (-sx, -sy);
            if (! visible.isEmpty())
                if (auto* xi = grab (display, window, visible.getX(), visible.getY(), (unsigned) visible.getWidth(), (unsigned) visible.getHeight(), AllPlanes, ZPixmap))
                {
                    if (xi->bits_per_pixel == 32)
                    {
                        img = juce::Image (juce::Image::RGB, xi->width, xi->height, false, juce::SoftwareImageType());
                        const juce::Image::BitmapData out (img, juce::Image::BitmapData::writeOnly);
                        for (int py = 0; py < xi->height; ++py)
                        {
                            const auto* line = reinterpret_cast<const juce::uint32*> (xi->data + (size_t) py * (size_t) xi->bytes_per_line);
                            for (int px = 0; px < xi->width; ++px)
                                out.setPixelColour (px, py, juce::Colour (line[px] | 0xff000000));
                        }
                    }
                    xi->f.destroy_image (xi);
                }
        }
        onError (oldHandler);
        close (display);
        return img;
    }

    void setWindowBehind (void* handle, bool behind)
    {
        const X x;
        const auto open = x.get (XOpenDisplay, "XOpenDisplay");
        const auto close = x.get (XCloseDisplay, "XCloseDisplay");
        const auto raise = x.get (XRaiseWindow, "XRaiseWindow");
        const auto lower = x.get (XLowerWindow, "XLowerWindow");
        if (! (open && close && raise && lower))
            return;
        if (auto* display = open (nullptr))
        {
            (behind ? lower : raise) (display, (::Window) (juce::pointer_sized_uint) handle);
            close (display);
        }
    }
}

#endif
