// src/app/ui.h - the state of the window and where everything is.  Shared by the drawing code, the mouse handling and the screenshots.  FIXED CONTRACT: do not edit.
// All screen positions are in device-independent pixels (1/96 inch), origin at the top left of the window's client area.
#pragma once
#include <string>
#include <vector>
#include "editor.h"
#include "engine.h"

struct ID2D1RenderTarget;

namespace ohm {

struct Rc {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool has(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
    float w() const { return x1 - x0; }
    float h() const { return y1 - y0; }
};

enum class Mode { Select, Wire, Place };
enum class Tab { Scope, Bode };
enum class Act { None, Run, Restart, New, Open, Save, Undo, Redo, Fit, Select, Wire, PlaceKind, PlaceGround, PlaceProbe, Field, TabScope, TabBode, Slower, Faster, Pause, Splitter };

struct UiState {
    float w = 1600, h = 1000;
    float scopeShare = 0.35f;                   ///< of the height below the toolbar, 0.15 to 0.7
    double zoom = 18;                           ///< pixels per grid unit, 4 to 80
    double originX = 0, originY = 0;            ///< screen position of grid point (0, 0)
    Mode mode = Mode::Select;
    Part::Type placeType = Part::Type::Component;
    std::string placeKind = "R";                ///< a TypeInfo name
    int placeRot = 0;
    Tab tab = Tab::Scope;
    bool scopePaused = false;
    std::vector<Curve> frozen;                  ///< what the paused scope shows
    float mouseX = -1, mouseY = -1;             ///< -1: not over the window
    bool wireStarted = false, wireHorizontalFirst = true;
    Pt wireStart;
    bool boxing = false;                        ///< box selection in progress
    Vec boxA, boxB;
    int editPart = -1;                          ///< the field being typed into (the window shows an edit box there)
    std::string editKey;
    std::string message;                        ///< shown in the status bar, red when messageIsError
    bool messageIsError = false;
    double animation = 0;                       ///< seconds, for the moving current dots
    std::string fileName;                       ///< "" for an unnamed document

    Vec toGrid(float x, float y) const { return {(x - originX) / zoom, (y - originY) / zoom}; }
    float sx(double gx) const { return static_cast<float>(originX + gx * zoom); }
    float sy(double gy) const { return static_cast<float>(originY + gy * zoom); }
};

struct Button {
    Rc r;
    Act act = Act::None;
    std::string kind;                           ///< PlaceKind: a TypeInfo name
    std::string key;                            ///< Field: the field's key
    std::string label, shortcut, tip;
    bool on = false, enabled = true;
};

struct UiLayout {
    Rc toolbar, palette, canvas, props, scope, status;
    Rc plot;                                    ///< the 10 x 8 grid inside the scope panel, or the Bode plot
    std::vector<Button> buttons;                ///< toolbar, palette (with symbols), property fields, scope controls and the splitter
};
/// The one place that decides positions.  Drawing and clicking both use it, so they always agree.
UiLayout layoutUi(const UiState& s, const Editor& e, const Engine& g);

/// Sets zoom and origin so that the whole circuit with its labels fills the canvas with a margin; an empty document: zoom 18, centred.
void fitView(UiState& s, const Editor& e, const Engine& g);

/// What the status bar says about the thing under the mouse ("R1  4.7kOhm   2.13 mA   10.0 V"), "" when nothing is there.
std::string describeHover(const UiState& s, const Editor& e, const Engine& g);

/// Draws one complete frame.  Keeps brushes, text formats and path geometries; call forget() when the render target was lost or changed.
class Renderer {
public:
    Renderer();
    ~Renderer();
    /// False: the render target is lost; the caller makes a new one and draws again.
    bool draw(ID2D1RenderTarget& rt, const UiState& s, const UiLayout& l, const Editor& e, const Engine& g, const BodeData& bode);
    void forget();
private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

/// The command line "--screenshot" mode of SPEC.md.  Returns the exit code; messages go to stderr.  Never shows a window.
int runScreenshot(const std::vector<std::wstring>& args);

}  // namespace ohm
