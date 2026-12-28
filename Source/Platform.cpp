#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <dpapi.h>
#include <vector>

#include "Platform.h"

#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "version.lib")

namespace Platform
{
    juce::String protectString (const juce::String& plainText)
    {
        if (plainText.isEmpty())
            return {};

        const auto utf8 = plainText.toStdString();
        DATA_BLOB in { (DWORD) utf8.size(), (BYTE*) utf8.data() };
        DATA_BLOB out {};

        if (! CryptProtectData (&in, L"VocalChain", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
            return {};

        juce::MemoryBlock block (out.pbData, out.cbData);
        LocalFree (out.pbData);
        return block.toBase64Encoding();
    }

    juce::String unprotectString (const juce::String& base64)
    {
        juce::MemoryBlock block;

        if (base64.isEmpty() || ! block.fromBase64Encoding (base64) || block.isEmpty())
            return {};

        DATA_BLOB in { (DWORD) block.getSize(), (BYTE*) block.getData() };
        DATA_BLOB out {};

        if (! CryptUnprotectData (&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out))
            return {};

        auto result = juce::String::fromUTF8 ((const char*) out.pbData, (int) out.cbData);
        SecureZeroMemory (out.pbData, out.cbData);
        LocalFree (out.pbData);
        return result;
    }

    double msSinceProcessStart()
    {
        FILETIME created {}, exited {}, kernel {}, user {}, now {};
        if (! GetProcessTimes (GetCurrentProcess(), &created, &exited, &kernel, &user))
            return 0.0;
        GetSystemTimePreciseAsFileTime (&now);
        const auto toInt = [] (const FILETIME& f) { return ((juce::uint64) f.dwHighDateTime << 32) | f.dwLowDateTime; };
        return (double) (toInt (now) - toInt (created)) / 10000.0;   // 100-ns-Schritte
    }

    int getProcessId()
    {
        return (int) GetCurrentProcessId();
    }

    juce::String getFileVersion (const juce::File& file)
    {
        const auto path = file.getFullPathName();
        DWORD handle = 0;
        const DWORD size = GetFileVersionInfoSizeW (path.toWideCharPointer(), &handle);

        if (size == 0)
            return {};

        juce::HeapBlock<char> data (size);
        if (! GetFileVersionInfoW (path.toWideCharPointer(), 0, size, data.getData()))
            return {};

        VS_FIXEDFILEINFO* info = nullptr;
        UINT len = 0;
        if (! VerQueryValueW (data.getData(), L"\\", (void**) &info, &len) || info == nullptr)
            return {};

        return juce::String ((int) HIWORD (info->dwProductVersionMS)) + "."
             + juce::String ((int) LOWORD (info->dwProductVersionMS)) + "."
             + juce::String ((int) HIWORD (info->dwProductVersionLS));
    }

    bool isFileInUse (const juce::File& file)
    {
        // Eine laufende .exe bzw. ein geladenes Plugin lässt sich nicht exklusiv zum Schreiben öffnen.
        if (! file.existsAsFile())
            return false;

        const HANDLE h = CreateFileW (file.getFullPathName().toWideCharPointer(), GENERIC_READ | GENERIC_WRITE,
                                      0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return GetLastError() == ERROR_SHARING_VIOLATION;

        CloseHandle (h);
        return false;
    }
}

#include <dwmapi.h>
#include <uxtheme.h>
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")

namespace Platform
{
    void setSeamlessCaption (void* hwnd, juce::uint32 backgroundArgb, juce::uint32 buttonArgb)
    {
        if (hwnd == nullptr)
            return;

        const auto toColorRef = [] (juce::uint32 argb) -> COLORREF
        {
            return RGB ((argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff);
        };

        // DWMWA_CAPTION_COLOR = 35, DWMWA_TEXT_COLOR = 36 (Windows 11)
        const COLORREF caption = toColorRef (backgroundArgb), text = toColorRef (buttonArgb);
        DwmSetWindowAttribute ((HWND) hwnd, 35, &caption, sizeof (caption));
        DwmSetWindowAttribute ((HWND) hwnd, 36, &text, sizeof (text));

        // Titeltext und Symbol nicht zeichnen - die Leiste ist nur Fläche mit den Fensterknöpfen
        WTA_OPTIONS options { WTNCA_NODRAWCAPTION | WTNCA_NODRAWICON, WTNCA_NODRAWCAPTION | WTNCA_NODRAWICON };
        SetWindowThemeAttribute ((HWND) hwnd, WTA_NONCLIENT, &options, sizeof (options));

        SetWindowPos ((HWND) hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }

    namespace
    {
        /** JUCE-Bild (ARGB) als Windows-Symbol mit Alphakanal. */
        HICON iconFromImage (const juce::Image& image)
        {
            const auto img = image.convertedToFormat (juce::Image::ARGB);
            const int w = img.getWidth(), h = img.getHeight();

            BITMAPV5HEADER header {};
            header.bV5Size = sizeof (header);
            header.bV5Width = w;
            header.bV5Height = -h;   // von oben nach unten
            header.bV5Planes = 1;
            header.bV5BitCount = 32;
            header.bV5Compression = BI_BITFIELDS;
            header.bV5RedMask = 0x00ff0000;
            header.bV5GreenMask = 0x0000ff00;
            header.bV5BlueMask = 0x000000ff;
            header.bV5AlphaMask = 0xff000000;

            void* bits = nullptr;
            HDC screen = GetDC (nullptr);
            HBITMAP colour = CreateDIBSection (screen, reinterpret_cast<BITMAPINFO*> (&header), DIB_RGB_COLORS, &bits, nullptr, 0);
            ReleaseDC (nullptr, screen);
            if (colour == nullptr || bits == nullptr)
                return nullptr;

            auto* pixels = static_cast<juce::uint32*> (bits);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    pixels[y * w + x] = img.getPixelAt (x, y).getARGB();   // nicht vormultipliziert, wie Windows es für Symbole will

            HBITMAP mask = CreateBitmap (w, h, 1, 1, nullptr);
            ICONINFO info { TRUE, 0, 0, mask, colour };
            HICON icon = CreateIconIndirect (&info);
            DeleteObject (colour);
            DeleteObject (mask);
            return icon;
        }
    }

    void setWindowIcons (void* hwnd, const juce::Image& smallIcon, const juce::Image& bigIcon)
    {
        if (hwnd == nullptr)
            return;

        // Alte Symbole erst nach dem Tausch freigeben (Windows benutzt sie bis dahin)
        static HICON currentSmall = nullptr, currentBig = nullptr;
        HICON newSmall = smallIcon.isValid() ? iconFromImage (smallIcon) : nullptr;
        HICON newBig   = bigIcon.isValid()   ? iconFromImage (bigIcon)   : nullptr;

        if (newSmall != nullptr) SendMessageW ((HWND) hwnd, WM_SETICON, ICON_SMALL, (LPARAM) newSmall);
        if (newBig != nullptr)   SendMessageW ((HWND) hwnd, WM_SETICON, ICON_BIG,   (LPARAM) newBig);

        if (newSmall != nullptr) { if (currentSmall != nullptr) DestroyIcon (currentSmall); currentSmall = newSmall; }
        if (newBig != nullptr)   { if (currentBig != nullptr)   DestroyIcon (currentBig);   currentBig = newBig; }
    }

    bool systemUsesLightTheme()
    {
        // Taskleiste/Startmenü (nicht die App-Farbe): HKCU\...\Themes\Personalize\SystemUsesLightTheme
        return juce::WindowsRegistry::getValue ("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize\\SystemUsesLightTheme",
                                                "0") == "1";
    }
}

#include <sddl.h>
#include <shellapi.h>
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")

namespace Platform
{
    juce::String currentUserSid()
    {
        HANDLE token = nullptr;
        if (! OpenProcessToken (GetCurrentProcess(), TOKEN_QUERY, &token))
            return {};

        DWORD size = 0;
        GetTokenInformation (token, TokenUser, nullptr, 0, &size);
        juce::HeapBlock<char> buffer (size);
        juce::String result;

        if (GetTokenInformation (token, TokenUser, buffer.getData(), size, &size))
        {
            LPWSTR text = nullptr;
            if (ConvertSidToStringSidW (reinterpret_cast<TOKEN_USER*> (buffer.getData())->User.Sid, &text))
            {
                result = juce::String (text);
                LocalFree (text);
            }
        }

        CloseHandle (token);
        return result;
    }

    bool runElevatedAndWait (const juce::File& exe, const juce::String& arguments, int timeoutMs)
    {
        SHELLEXECUTEINFOW info {};
        info.cbSize = sizeof (info);
        info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        info.lpVerb = L"runas";
        info.lpFile = exe.getFullPathName().toWideCharPointer();
        info.lpParameters = arguments.toWideCharPointer();
        info.nShow = SW_HIDE;

        if (! ShellExecuteExW (&info) || info.hProcess == nullptr)
            return false;   // abgelehnt oder nicht startbar

        const bool finished = WaitForSingleObject (info.hProcess, (DWORD) timeoutMs) == WAIT_OBJECT_0;
        DWORD exitCode = 1;
        GetExitCodeProcess (info.hProcess, &exitCode);
        CloseHandle (info.hProcess);
        return finished && exitCode == 0;
    }

    bool grantUserModify (const juce::File& folder, const juce::String& sid)
    {
        if (sid.isEmpty() || ! folder.isDirectory())
            return false;

        juce::ChildProcess icacls;
        if (! icacls.start (juce::StringArray { "icacls", folder.getFullPathName(), "/grant", "*" + sid + ":(OI)(CI)M" }))
            return false;

        icacls.waitForProcessToFinish (30000);
        return icacls.getExitCode() == 0;
    }
}

#include <shlobj.h>
#include <objbase.h>
#pragma comment(lib, "ole32.lib")

namespace Platform
{
    int retargetShortcuts (const juce::File& oldTarget, const juce::File& newTarget, const juce::String& newName,
                           const juce::File& onlyInFolderForTesting)
    {
        const bool comStarted = SUCCEEDED (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED));
        int changed = 0;

        const auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
        std::vector<std::pair<juce::File, bool>> places = {   // Ordner, darf umbenannt werden
            { appData.getChildFile ("Microsoft").getChildFile ("Windows").getChildFile ("Start Menu").getChildFile ("Programs"), true },
            { juce::File::getSpecialLocation (juce::File::userDesktopDirectory), true },
            { appData.getChildFile ("Microsoft").getChildFile ("Internet Explorer").getChildFile ("Quick Launch")
                     .getChildFile ("User Pinned").getChildFile ("TaskBar"), false },  // Name lassen, sonst löst sich die Anheftung
        };
        if (onlyInFolderForTesting != juce::File())
            places = { { onlyInFolderForTesting, true } };

        for (auto& [folder, mayRename] : places)
        {
            if (! folder.isDirectory())
                continue;

            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*.lnk", juce::File::findFiles))
            {
                const auto lnk = entry.getFile();
                IShellLinkW* link = nullptr;
                if (FAILED (CoCreateInstance (CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**) &link)))
                    continue;

                IPersistFile* file = nullptr;
                if (SUCCEEDED (link->QueryInterface (IID_IPersistFile, (void**) &file)))
                {
                    wchar_t target[MAX_PATH] = {};
                    if (SUCCEEDED (file->Load (lnk.getFullPathName().toWideCharPointer(), STGM_READWRITE))
                        && SUCCEEDED (link->GetPath (target, MAX_PATH, nullptr, 0))
                        && juce::File (juce::String (target)) == oldTarget)
                    {
                        link->SetPath (newTarget.getFullPathName().toWideCharPointer());
                        link->SetWorkingDirectory (newTarget.getParentDirectory().getFullPathName().toWideCharPointer());
                        link->SetIconLocation (newTarget.getFullPathName().toWideCharPointer(), 0);
                        if (SUCCEEDED (file->Save (lnk.getFullPathName().toWideCharPointer(), TRUE)))
                        {
                            ++changed;
                            if (mayRename && lnk.getFileNameWithoutExtension() != newName)
                                if (const auto renamed = lnk.getSiblingFile (newName + ".lnk"); ! renamed.exists())
                                    lnk.moveFileTo (renamed);
                        }
                    }
                    file->Release();
                }
                link->Release();
            }
        }

        if (comStarted)
            CoUninitialize();
        return changed;
    }

    void waitForProcessExit (int processId, int timeoutMs)
    {
        if (HANDLE h = OpenProcess (SYNCHRONIZE, FALSE, (DWORD) processId))
        {
            WaitForSingleObject (h, (DWORD) timeoutMs);
            CloseHandle (h);
        }
    }
}

namespace Platform
{
    bool createShortcut (const juce::File& target, const juce::File& lnk, const juce::String& description)
    {
        const bool comStarted = SUCCEEDED (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED));
        bool ok = false;
        IShellLinkW* link = nullptr;
        if (SUCCEEDED (CoCreateInstance (CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**) &link)))
        {
            link->SetPath (target.getFullPathName().toWideCharPointer());
            link->SetWorkingDirectory (target.getParentDirectory().getFullPathName().toWideCharPointer());
            link->SetIconLocation (target.getFullPathName().toWideCharPointer(), 0);
            link->SetDescription (description.toWideCharPointer());
            IPersistFile* file = nullptr;
            if (SUCCEEDED (link->QueryInterface (IID_IPersistFile, (void**) &file)))
            {
                lnk.getParentDirectory().createDirectory();
                lnk.deleteFile();
                ok = SUCCEEDED (file->Save (lnk.getFullPathName().toWideCharPointer(), TRUE));
                file->Release();
            }
            link->Release();
        }
        if (comStarted)
            CoUninitialize();
        return ok;
    }

    int refreshShortcuts (const juce::File& target, const juce::String& newName, const juce::StringArray& oldNames,
                          const juce::File& onlyInFolderForTesting)
    {
        const bool comStarted = SUCCEEDED (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED));
        int changed = 0;

        const auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
        std::vector<std::pair<juce::File, bool>> places = {
            { appData.getChildFile ("Microsoft").getChildFile ("Windows").getChildFile ("Start Menu").getChildFile ("Programs"), true },
            { juce::File::getSpecialLocation (juce::File::userDesktopDirectory), true },
            { appData.getChildFile ("Microsoft").getChildFile ("Internet Explorer").getChildFile ("Quick Launch")
                     .getChildFile ("User Pinned").getChildFile ("TaskBar"), false },
        };
        if (onlyInFolderForTesting != juce::File())
            places = { { onlyInFolderForTesting, true } };

        const auto targetPath = target.getFullPathName();
        for (auto& [folder, mayRename] : places)
        {
            if (! folder.isDirectory())
                continue;

            for (const auto& entry : juce::RangedDirectoryIterator (folder, true, "*.lnk", juce::File::findFiles))
            {
                const auto lnk = entry.getFile();
                IShellLinkW* link = nullptr;
                if (FAILED (CoCreateInstance (CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**) &link)))
                    continue;

                IPersistFile* file = nullptr;
                if (SUCCEEDED (link->QueryInterface (IID_IPersistFile, (void**) &file)))
                {
                    wchar_t path[MAX_PATH] = {}, icon[MAX_PATH] = {};
                    int iconIndex = 0;
                    if (SUCCEEDED (file->Load (lnk.getFullPathName().toWideCharPointer(), STGM_READWRITE))
                        && SUCCEEDED (link->GetPath (path, MAX_PATH, nullptr, 0))
                        && juce::File (juce::String (path)) == target)
                    {
                        link->GetIconLocation (icon, MAX_PATH, &iconIndex);
                        bool saved = false;
                        if (! juce::String (icon).equalsIgnoreCase (targetPath) || iconIndex != 0)
                        {
                            link->SetIconLocation (targetPath.toWideCharPointer(), 0);
                            saved = SUCCEEDED (file->Save (lnk.getFullPathName().toWideCharPointer(), TRUE));
                        }

                        bool renamed = false;
                        if (mayRename && oldNames.contains (lnk.getFileNameWithoutExtension(), true))
                            if (const auto to = lnk.getSiblingFile (newName + ".lnk"); ! to.exists())
                                renamed = lnk.moveFileTo (to);

                        if (saved || renamed)
                            ++changed;
                    }
                    file->Release();
                }
                link->Release();
            }
        }

        if (comStarted)
            CoUninitialize();
        return changed;
    }

    juce::File shortcutTarget (const juce::File& lnk)
    {
        const bool comStarted = SUCCEEDED (CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED));
        juce::File result;
        IShellLinkW* link = nullptr;
        if (SUCCEEDED (CoCreateInstance (CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, (void**) &link)))
        {
            IPersistFile* file = nullptr;
            if (SUCCEEDED (link->QueryInterface (IID_IPersistFile, (void**) &file)))
            {
                wchar_t target[MAX_PATH] = {};
                if (SUCCEEDED (file->Load (lnk.getFullPathName().toWideCharPointer(), STGM_READ))
                    && SUCCEEDED (link->GetPath (target, MAX_PATH, nullptr, 0)) && target[0] != 0)
                    result = juce::File (juce::String (target));
                file->Release();
            }
            link->Release();
        }
        if (comStarted)
            CoUninitialize();
        return result;
    }

    juce::File downloadsFolder()
    {
        PWSTR path = nullptr;
        juce::File result;
        if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_Downloads, 0, nullptr, &path)) && path != nullptr)
            result = juce::File (juce::String (path));
        if (path != nullptr)
            CoTaskMemFree (path);
        return result != juce::File() ? result : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads");
    }
}

//==============================================================================
// Gegenstücke zu PlatformLinux.cpp

namespace Platform
{
    namespace
    {
        juce::File powershell()
        {
            return juce::File::getSpecialLocation (juce::File::windowsSystemDirectory).getChildFile ("WindowsPowerShell\\v1.0\\powershell.exe");
        }

        juce::String psQuote (const juce::String& s) { return "'" + s.replace ("'", "''") + "'"; }

        juce::String waitForThisProcess()
        {
            return "-NoProfile -WindowStyle Hidden -Command \"Wait-Process -Id " + juce::String (getProcessId())
                 + " -Timeout 30 -ErrorAction SilentlyContinue; ";
        }
    }

    juce::String assetName (const juce::String& windowsAsset)  { return windowsAsset; }

    void hideFolder (const juce::File& folder)
    {
        const auto path = folder.getFullPathName();
        const auto attributes = GetFileAttributesW (path.toWideCharPointer());
        if (attributes != INVALID_FILE_ATTRIBUTES)
            SetFileAttributesW (path.toWideCharPointer(), attributes | FILE_ATTRIBUTE_HIDDEN);
    }

    juce::File programsRoot()
    {
        return juce::File::getSpecialLocation (juce::File::windowsLocalAppData).getChildFile ("Programs");
    }

    juce::File startMenuRoot()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Microsoft\\Windows\\Start Menu\\Programs");
    }

    juce::String settingsFolder()  { return "PluginLauncher"; }

    void writeFileVersion (const juce::File&, const juce::String&) {}

    bool startAfterExit (const juce::File& exe, const juce::String& args)
    {
        auto cmd = waitForThisProcess() + "Start-Process -FilePath " + psQuote (exe.getFullPathName());
        if (args.isNotEmpty())
            cmd << " -ArgumentList " << psQuote (args.replace ("\"", "\\\""));
        cmd << "\"";
        return powershell().startAsProcess (cmd);
    }

    void deleteFolderAfterExit (const juce::File& folder)
    {
        powershell().startAsProcess (waitForThisProcess() + "Start-Sleep -Milliseconds 300; Remove-Item -LiteralPath "
                                     + psQuote (folder.getFullPathName()) + " -Recurse -Force -ErrorAction SilentlyContinue\"");
    }
}

namespace Platform
{
    juce::Image captureWindow (void* handle)
    {
        const auto hwnd = (HWND) handle;
        RECT r {};
        if (! IsWindow (hwnd) || ! GetClientRect (hwnd, &r) || r.right < 1 || r.bottom < 1)
            return {};

        const int w = r.right, h = r.bottom;
        BITMAPINFO info {};
        info.bmiHeader.biSize = sizeof (info.bmiHeader);
        info.bmiHeader.biWidth = w;
        info.bmiHeader.biHeight = -h;      // oben beginnt es
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;

        const auto screen = GetDC (nullptr);
        const auto dc = CreateCompatibleDC (screen);
        void* pixels = nullptr;
        const auto bitmap = CreateDIBSection (screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        juce::Image img;
        if (bitmap != nullptr && pixels != nullptr)
        {
            const auto old = SelectObject (dc, bitmap);
            // 3 = nur der Inhalt (PW_CLIENTONLY) und auch, was die Grafikkarte zeichnet (PW_RENDERFULLCONTENT, ab Windows 8.1)
            if (! PrintWindow (hwnd, dc, 3))
                PrintWindow (hwnd, dc, 1);
            GdiFlush();
            img = juce::Image (juce::Image::RGB, w, h, false, juce::SoftwareImageType());
            const juce::Image::BitmapData out (img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < h; ++y)
            {
                const auto* line = static_cast<const juce::uint32*> (pixels) + (size_t) y * (size_t) w;
                for (int x = 0; x < w; ++x)
                    out.setPixelColour (x, y, juce::Colour (line[x] | 0xff000000));
            }
            SelectObject (dc, old);
        }
        if (bitmap != nullptr) DeleteObject (bitmap);
        DeleteDC (dc);
        ReleaseDC (nullptr, screen);
        return img;
    }

    void setWindowBehind (void* handle, bool behind)
    {
        SetWindowPos ((HWND) handle, behind ? HWND_BOTTOM : HWND_TOP, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE);
    }
}
