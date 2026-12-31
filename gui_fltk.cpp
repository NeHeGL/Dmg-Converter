/*
 * gui_fltk.cpp — Drag-and-drop window for Linux and macOS
 * Looks and works like the Windows window in gui.cpp.
 * Part of dmgconverter  —  2026 Jeff Molofee (NeHe)
 */
#include <FL/Fl.H>
#include <FL/Fl_Double_Window.H>
#include <FL/Fl_Native_File_Chooser.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>

#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "dmg-converter.h"

namespace {

const Fl_Color BG     = fl_rgb_color(26, 32, 44);
const Fl_Color PANEL  = fl_rgb_color(45, 55, 72);
const Fl_Color BORDER = fl_rgb_color(74, 85, 104);
const Fl_Color HOVER  = fl_rgb_color(99, 179, 237);
const Fl_Color WHITE  = fl_rgb_color(255, 255, 255);
const Fl_Color DIM    = fl_rgb_color(160, 174, 192);
const Fl_Color ERRORC = fl_rgb_color(252, 129, 129);
const Fl_Color TRACK  = fl_rgb_color(61, 74, 92);
const Fl_Color FILL   = fl_rgb_color(43, 108, 176);

std::string fileName(const std::string& path) {
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool isDmg(const std::string& path) {
    if (path.size() < 4) return false;
    std::string ext = path.substr(path.size() - 4);
    for (char& c : ext) c = (char)tolower((unsigned char)c);
    return ext == ".dmg";
}

// A dropped file arrives as a path or as a file:// address with %xx escapes.
std::string droppedPath(const std::string& text) {
    std::string line = text.substr(0, text.find_first_of("\r\n"));
    if (line.rfind("file://", 0) != 0) return line;
    std::string path;
    for (size_t i = 7; i < line.size(); ++i) {
        if (line[i] == '%' && i + 2 < line.size()) {
            path += (char)strtol(line.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else {
            path += line[i];
        }
    }
    return path;
}

class Window : public Fl_Double_Window {
public:
    Window() : Fl_Double_Window(540, 460, "DmgConverter") {
        end();
        size_range(420, 360);
        resizable(this);
    }

    void startConversion(const std::string& dmg) {
        if (converting) return;
        converting = true;
        progress = 0;
        setStatus("Converting  " + fileName(dmg) + "...", DIM);
        size_t dot = dmg.rfind('.');
        std::string out = dmg.substr(0, dot) + ".img";
        if (out == dmg) out += ".img";
        std::thread([this, dmg, out]() {
            try {
                convertDmgToIso(dmg, out, [this](int pct, const std::string& msg) {
                    post({this, pct, msg, false, false, ""});
                });
                post({this, 100, "Done — " + fileName(out), true, false, out});
            } catch (const std::exception& e) {
                post({this, 0, e.what(), true, true, ""});
            }
        }).detach();
    }

private:
    struct Update {
        Window* window;
        int percent;
        std::string text;
        bool done, failed;
        std::string output;
    };

    int progress = 0;
    bool converting = false, dragOver = false;
    std::string status = "Ready — drop a DMG file to begin";
    Fl_Color statusColour = DIM;

    // The worker thread hands each update to the window's own thread.
    static void post(const Update& u) {
        Fl::awake(apply, new Update(u));
    }

    static void apply(void* data) {
        Update* u = static_cast<Update*>(data);
        Window* w = u->window;
        if (u->failed) {
            w->converting = false;
            w->progress = 0;
            w->setStatus(u->text, ERRORC);
            fl_message_title("Conversion failed");
            fl_alert("%s", u->text.c_str());
        } else {
            w->progress = u->percent;
            w->setStatus(u->text, u->done ? WHITE : DIM);
            if (u->done) {
                w->converting = false;
                fl_message_title("Done");
                fl_message("Conversion complete!\n\nSaved to:\n%s", u->output.c_str());
            }
        }
        delete u;
    }

    void setStatus(const std::string& text, Fl_Color colour) {
        status = text;
        statusColour = colour;
        redraw();
    }

    void browse() {
        Fl_Native_File_Chooser chooser(Fl_Native_File_Chooser::BROWSE_FILE);
        chooser.title("Choose a DMG file");
        chooser.filter("Apple Disk Image\t*.dmg");
        if (chooser.show() == 0) startConversion(chooser.filename());
    }

    void centred(const char* text, int y, int size, Fl_Font font, Fl_Color colour) {
        fl_font(font, size);
        fl_color(colour);
        fl_draw(text, 30, y, w() - 60, size + 8, FL_ALIGN_CENTER | FL_ALIGN_CLIP, nullptr, 0);
    }

    static void rounded(int x, int y, int width, int height, Fl_Color colour) {
        fl_draw_box(FL_RFLAT_BOX, x, y, width, height, colour);
    }

    void draw() override {
        const int pad = 24, W = w(), H = h();
        fl_rectf(0, 0, W, H, BG);

        fl_font(FL_HELVETICA_BOLD, 22);
        fl_color(WHITE);
        fl_draw("DMG Converter", pad, 20, W - 2 * pad, 30, FL_ALIGN_LEFT, nullptr, 0);
        fl_font(FL_HELVETICA, 12);
        fl_color(DIM);
        fl_draw("Apple Disk Image → IMG", pad, 50, W - 2 * pad, 20, FL_ALIGN_LEFT, nullptr, 0);

        const int top = 80, bottom = H - 80;
        rounded(pad, top, W - 2 * pad, bottom - top, PANEL);
        fl_color(dragOver ? HOVER : BORDER);
        fl_line_style(FL_DASH, 2);
        fl_rect(pad + 10, top + 10, W - 2 * pad - 20, bottom - top - 20);
        fl_line_style(0);

        const int middle = (top + bottom) / 2, cx = W / 2;
        fl_rectf(cx - 30, middle - 58, 26, 10, HOVER);    // folder tab
        fl_rectf(cx - 30, middle - 50, 60, 38, HOVER);    // folder body
        centred("Drop your DMG file here", middle - 4, 20, FL_HELVETICA_BOLD, WHITE);
        centred("or click to browse  —  conversion starts automatically",
                middle + 28, 12, FL_HELVETICA, DIM);
        centred("2026 Jeff Molofee", middle + 58, 12, FL_HELVETICA, DIM);

        rounded(pad, H - 60, W - 2 * pad, 14, TRACK);
        if (progress > 0) {
            int width = (W - 2 * pad) * progress / 100;
            rounded(pad, H - 60, width < 14 ? 14 : width, 14, FILL);
        }
        centred(status.c_str(), H - 40, 12, FL_HELVETICA, statusColour);
    }

    int handle(int event) override {
        switch (event) {
        case FL_ENTER:
            cursor(FL_CURSOR_HAND);
            return 1;
        case FL_PUSH:
            return 1;
        case FL_RELEASE:
            if (!converting && Fl::event_button() == FL_LEFT_MOUSE) browse();
            return 1;
        case FL_DND_ENTER:
        case FL_DND_DRAG:
            dragOver = true;
            redraw();
            return 1;
        case FL_DND_LEAVE:
            dragOver = false;
            redraw();
            return 1;
        case FL_DND_RELEASE:
            return 1;                                   // the file follows as FL_PASTE
        case FL_PASTE: {
            dragOver = false;
            std::string path = droppedPath(std::string(Fl::event_text(), Fl::event_length()));
            if (isDmg(path)) startConversion(path);
            redraw();
            return 1;
        }
        default:
            return Fl_Double_Window::handle(event);
        }
    }
};

}  // namespace

int RunGui(const char* program) {
    Fl::lock();                                         // the worker thread posts updates
    Fl::visual(FL_DOUBLE | FL_RGB);
    fl_message_hotspot(0);
    Window window;
    window.xclass("DMG-Converter");
    char* argv[] = {const_cast<char*>(program), nullptr};
    window.show(1, argv);
    return Fl::run();
}
