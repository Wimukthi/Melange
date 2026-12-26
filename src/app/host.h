// src/app/host.h - what App needs from the window (and the tests' fake windows give it).  No Windows headers.
#pragma once
#include <string>
#include "ui.h"

namespace ohm {

struct Picture;   // picture.h

/// What App needs from the window.  Paths are UTF-8.
class Host {
public:
    enum class Answer { Save, Discard, Cancel };
    enum class Printed { Done, Cancelled, Failed };
    virtual ~Host() = default;
    virtual std::string askOpen() = 0;                                  ///< the open dialog; "" = cancelled
    virtual std::string askSaveAs(const std::string& suggested) = 0;    ///< the save dialog; "" = cancelled
    virtual std::string askSketch() { return {}; }                      ///< the open dialog for a sketch (.ino); "" = cancelled
    virtual std::string askSaveSketch(const std::string&) { return {}; }   ///< the save dialog for one
    virtual std::string askExport(const std::string&) { return {}; }    ///< the save dialog for a SPICE netlist (.cir); "" = cancelled
    virtual std::string askCsv(const std::string&) { return {}; }       ///< the save dialog for CSV (.csv); "" = cancelled
    virtual std::string askPicture(const std::string&) { return {}; }   ///< the save dialog for a picture (.pdf or .svg); "" = cancelled
    virtual Printed print(const Picture&) { return Printed::Cancelled; }   ///< the print dialog, then one page
    virtual Answer askUnsaved(const std::string& name) = 0;             ///< "Save the changes to ...?"
    virtual void showEdit(const Rc& r, const std::string& text) = 0;    ///< an edit box over a property value, all text selected, with the focus
    /// The component editor's: a model's text from the clipboard, from a file the person picks, the example, or their own
    /// component of that name ("" for none); saving one and reading the library again ("" done, else why not); an edit
    /// box of many lines, whose text comes to editDone when it loses the focus.  hideEdit hides it too.
    enum class ModelFrom { Clipboard, File, Example, Own, Question, Services, Words, Hints };   ///< Hints: lib/Hints.txt, "blocks" lib/Blocks.txt, "own" and "own blocks" the person's; Words: lib/AI NAME.txt; Question: the wording of the one for an AI; Services: those that can be asked (core/service.h)
    virtual std::string modelText(ModelFrom, const std::string&) { return {}; }
    virtual bool copyText(const std::string&) { return false; }         ///< onto the clipboard
    /// A PDF the person chooses, read (nothing in it: none chosen).  Is a key kept for a service's host; keeping one ("":
    /// forgetting it), "" done, else why not: it goes to Windows, never back to the App.  A question to a service, which is told
    /// of by FrameDesk::aiNews under the number returned, and stopping it.
    virtual Datasheet askDatasheet() { return {}; }
    virtual bool keyKept(const std::string&) { return false; }
    virtual std::string keepKey(const std::string&, const std::string&) { return "Cannot keep a key here"; }
    virtual int askAi(const AiAsk&) { return 0; }
    virtual void stopAi() {}
    virtual std::string saveComponent(const std::string&, const std::string&) { return "Cannot save a component here"; }
    virtual std::string saveTip(const std::string&, const std::string&) { return "Cannot keep a tip here"; }   ///< a rule of the drawing assistant, by its name; "" done, else why not
    virtual void showText(const Rc&, const std::string&) {}
    virtual void hideEdit() = 0;
    virtual void typeEdit(const std::string&, bool) {}                  ///< text into the open edit box: in place of all of it, or at the caret
    virtual void endEdit() {}                                           ///< as if Enter were pressed in it
    virtual void settingsChanged() {}                                   ///< a setting changed: write the file, colour the window
    virtual bool saveScheme(const std::string&, const std::string&) { return false; }   ///< a colour scheme's name and file text
    virtual std::string saveLayout(const std::string&) { return "Cannot save a layout here"; }   ///< the panels as they are, under this name; "" done, else why not
    virtual void checkUpdates() {}
    virtual void installUpdate() {}
    virtual void openLink(const std::string&) {}
    virtual void wake() {}                                              ///< from a worker thread: call tick soon (a job is done)
    /// A panel's header was dragged: the window moves the panel's window with the mouse (making one for a docked panel,
    /// with the point (gx, gy) of the panel under the mouse), the markers showing (App::dockHover, App::dockDrop).
    virtual void dragPanel(Surface, float, float) {}
    /// A panel's window is to open (or move) with its client area's top left at (x, y) of the main window's; and where
    /// the mouse is, in the main window's client area (false: the mouse events say).
    virtual void placePanel(Surface, float, float) {}
    virtual bool mouseInMain(float&, float&) { return false; }
};

}  // namespace ohm
