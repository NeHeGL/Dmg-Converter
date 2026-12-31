/*
 * main.cpp — Entry point for dmgconverter
 * No args  → GUI mode (no console window)
 * Any args → CLI mode (uses existing console)
 *
 * 2026 Jeff Molofee (NeHe)
 */

#include <string>
#include <vector>
#include "dmg-converter.h"

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include <cstdio>
#include <cstring>
#include "dmg-converter.h"

// Declared in gui.cpp
int RunGui(HINSTANCE hInstance);

// ── CLI helpers ───────────────────────────────────────────────────────────────

// When a GUI-subsystem exe attaches to the parent console with
// AttachConsole(), cmd.exe has already printed its prompt and is blocked
// waiting for the child process to finish.  It won't re-issue a new prompt
// until it sees input in the console input buffer.
//
// We inject a synthetic Enter keypress into the console input buffer.
// Because cmd is blocked on WaitForSingleObject waiting for our process to
// exit, it won't actually read that Enter until AFTER we return from WinMain
// and the process truly exits.  So the ordering is always:
//   1. Our output (written synchronously to the screen buffer)
//   2. Process exits
//   3. Cmd wakes up, reads the injected Enter, re-prompts
//
// We open the CONIN$ handle before doing anything else so we have a valid
// kernel object reference regardless of what happens later.
static HANDLE g_hConIn = INVALID_HANDLE_VALUE;

static void injectEnterKeystroke() {
    if (g_hConIn == INVALID_HANDLE_VALUE) return;

    INPUT_RECORD ir[2] = {};
    ir[0].EventType                        = KEY_EVENT;
    ir[0].Event.KeyEvent.bKeyDown          = TRUE;
    ir[0].Event.KeyEvent.wRepeatCount      = 1;
    ir[0].Event.KeyEvent.wVirtualKeyCode   = VK_RETURN;
    ir[0].Event.KeyEvent.wVirtualScanCode  = static_cast<WORD>(
        MapVirtualKeyW(VK_RETURN, MAPVK_VK_TO_VSC));
    ir[0].Event.KeyEvent.uChar.UnicodeChar = L'\r';
    ir[0].Event.KeyEvent.dwControlKeyState = 0;

    ir[1]                                  = ir[0];
    ir[1].Event.KeyEvent.bKeyDown          = FALSE;

    DWORD written = 0;
    WriteConsoleInputW(g_hConIn, ir, 2, &written);
    CloseHandle(g_hConIn);
    g_hConIn = INVALID_HANDLE_VALUE;
}

// ── WinMain ───────────────────────────────────────────────────────────────────
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR lpCmdLine, int) {
    // Parse command line into argc/argv
    int argc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &argc);

    // Convert wide args to UTF-8 strings
    std::vector<std::string> args;
    for (int i = 0; i < argc; ++i) {
        int len = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
        std::string s(len - 1, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, s.data(), len, nullptr, nullptr);
        args.push_back(s);
    }
    LocalFree(wargv);

    // No arguments (just the exe name) → GUI
    if (argc <= 1)
        return RunGui(hInstance);

    // Has arguments → CLI mode.
    // We're a GUI-subsystem exe (no console by default). Attach to parent console
    // (the terminal that launched us), or allocate a new one.
    bool attachedToParent = AttachConsole(ATTACH_PARENT_PROCESS);
    if (!attachedToParent)
        AllocConsole();

    // Reopen CRT streams to the console.
    FILE* dummy;
    freopen_s(&dummy, "CONOUT$", "w", stdout);
    freopen_s(&dummy, "CONOUT$", "w", stderr);
    freopen_s(&dummy, "CONIN$",  "r", stdin);

    // Grab the CONIN$ handle immediately so we can inject Enter at the end.
    // cmd is blocked waiting for us; it will only process the injected Enter
    // after our process exits — so output always appears before the prompt.
    if (attachedToParent) {
        g_hConIn = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
        // cmd has already rendered its next prompt on the current line.
        // Overwrite it with spaces then carriage-return back to column 0,
        // so the first line of our output starts cleanly on a fresh line.
        printf("\r%*s\r", 79, "");
    }

    int code = runCli(args);
    fflush(stdout);
    if (attachedToParent) injectEnterKeystroke();
    return code;
}

#else   // Linux and macOS

int RunGui(const char* program);

int main(int argc, char** argv) {
    if (argc <= 1)
        return RunGui(argv[0]);
    return runCli(std::vector<std::string>(argv, argv + argc));
}

#endif
