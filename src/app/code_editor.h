// src/app/code_editor.h - the program editor: a window of its own for the C program of a microcontroller, with colours,
// marks where something is wrong, words that complete themselves, and beside the text the chip's pins, the functions and
// programs to begin with, below it the problems and what the program sends.
//   code_text.cpp, code_brackets.cpp   the text (code_text.h)
//   code_book.cpp                      colours, and what is known of every word
//   code_editor.cpp                    opening, checking, uploading; where everything is
//   code_files.cpp                     sketches from files and to them
//   code_keys.cpp, code_mouse.cpp      what keys and the mouse do
//   render_code.cpp, render_code_side.cpp, window_code.cpp   its picture and its window
#pragma once
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "../core/sch_code.h"
#include "code_text.h"
#include "ui_parts.h"

struct ID2D1RenderTarget;

namespace ohm {

class App;
struct Mods;
enum class MouseButton;

enum class CodeKind { Plain, Word, Type, Number, Text, Comment, Directive, Function, Known, Register, Own };
struct CodeRun { int from = 0, to = 0; CodeKind kind = CodeKind::Plain; };   ///< bytes of the line

/// What is known of a name: shown in the list of completions, beside the mouse and in the lists at the side.
struct CodeHint {
    std::string name, shape, about;  ///< shape: "digitalWrite(pin, level)"
    std::string put;                 ///< what completing it puts in, a ^ where the caret goes; "" the name
    CodeKind kind = CodeKind::Plain;
};
class CodeBook {
public:
    explicit CodeBook(const sim::CChip& chip);
    const std::vector<CodeHint>& all() const { return all_; }
    const CodeHint* find(const std::string& name) const;     ///< null: not known
    CodeKind kindOf(const std::string& word) const;
    /// The colours of a line; inComment: whether it begins inside a /* */ comment, and whether the next one does.
    std::vector<CodeRun> colours(const std::string& line, bool& inComment) const;
    /// What could be meant by the beginning of a word: those that begin so first; the text's own names too.
    std::vector<CodeHint> matches(const std::string& begun, const CodeText& text, CodePos at) const;
private:
    void library(const std::string& file, const std::string& text);
    std::vector<CodeHint> all_;
    std::map<std::string, std::vector<CodeHint>> libraries_;   ///< by the name in #include: what their classes do
    std::map<std::string, size_t> at_;
};
/// Whether a line of the text begins inside a comment.
bool codeInComment(const CodeText& text, int line);
/// What the word from this column on belongs to: "Serial." after that, "String." after any other dot, else "".
std::string codeOwner(const std::string& line, int column);
/// The function whose brackets p is in, and which of its values: "map(x, |" is map, 1.  "" outside of one.
std::string codeCallAt(const CodeText& text, CodePos p, int& value);

struct CodeButton { Rc r; std::string key, label, tip; bool on = false, enabled = true; };

/// A row of the list at the side.
struct CodeRow { std::string name, note, about, key; };      ///< key: what a click does: "put:...", "take:2", "" nothing

struct CodeEditor {
    bool open = false;
    int opened = 0;                          ///< counts the openings: the window comes to the front
    std::vector<std::string> sheet;          ///< the blocks to the part's sheet ...
    std::string id;                          ///< ... and its name
    std::string chipName;
    std::shared_ptr<const sim::CChip> chip;
    std::shared_ptr<const CodeBook> book;
    CodeText text;
    std::vector<CodeRow> programs;           ///< those to begin with that work on this chip
    std::string file;                        ///< the sketch it was opened from or saved as, without .ino
    std::string placed;                      ///< the program the chip has
    std::vector<sim::CProblem> problems;     ///< of the text as it was last checked
    int checked = -1;                        ///< the revision that was
    double quiet = 0;                        ///< seconds since the last change
    long ram = 0;                            ///< bytes its variables take
    float w = 1040, h = 740, size = 14;      ///< the window's inside; the letters
    float top = 0, left = 0;                 ///< scrolled away, in lines and pixels
    bool list = false;                       ///< the completions
    std::vector<CodeHint> found;
    int hot = 0, listTop = 0;
    int find = 0;                            ///< 0 closed, 1 the text to find is typed, 2 its replacement, 3 open, the program is typed
    std::string what, with;
    int side = 0, sideTop = 0, sideHot = -1; ///< 0 pins, 1 functions, 2 programs
    int bottom = 0, bottomTop = 0;           ///< 0 problems, 1 serial
    bool stay = true;                        ///< the serial text shows its end
    std::string says;
    bool wrong = false;
    double saidFor = 0;
    std::string circuit;                     ///< why the simulation does not run, "" when it does
    MicroStatus status;                      ///< of the chip, now
    std::vector<double> volts;               ///< at its pins
    double seen = 0;                         ///< since those were read
    float mouseX = -1, mouseY = -1;
    double still = 0, blink = 0;
    int drag = 0;                            ///< 1 text is selected, 2 the scroll bar, 3 the serial text's
    bool dirty = true;                       ///< to be drawn again

    bool changed() const { return text.text() != placed; }
    float wide() const { return size * 1126.0f / 2048.0f; }   ///< of a letter of the font
    float high() const { return static_cast<float>(static_cast<int>(size * 1.45f + 0.5f)); }
};

struct CodeGeom {
    Rc bar, gutter, text, scroll, side, sideList, sideAbout, bottom, bottomList, status, find, list;
    std::vector<CodeButton> buttons;
    int rows = 1, sideRows = 1, bottomRows = 1, listRows = 0;
};
CodeGeom codeGeom(const CodeEditor& e);
std::vector<CodeRow> codeSideRows(const CodeEditor& e);
std::vector<std::string> codeSerialLines(const CodeEditor& e);
/// Where a place in the text is drawn (the top left of its letter), and which place is at a point.
void codeXY(const CodeEditor& e, const CodeGeom& g, CodePos p, float& x, float& y);
CodePos codeAt(const CodeEditor& e, const CodeGeom& g, float x, float y);
/// The words beside the mouse or the caret: "" for none.
CodeHint codeTip(const CodeEditor& e, const CodeGeom& g, float& x, float& y);

/// The keys the editor takes besides App's.
enum : int { kCodeHome = 400, kCodeEnd, kCodePageUp, kCodePageDown, kCodeF3, kCodeF8, kCodeSlash };

struct CodeDesk {
    static bool open(App& a, int part);      ///< false: not a microcontroller
    static void close(App& a);               ///< its program goes to the chip
    static bool upload(App& a);              ///< the text into the part; false while something is wrong in it
    static void settle(App& a);              ///< before the file is saved or closed: the text into the part, right or wrong
    static bool openSketch(App& a, const std::string& path);   ///< a sketch's file (code_files.cpp): into the open editor, else into the chip that is meant or a new Arduino Uno
    static void openFile(App& a);            ///< asks which
    static void saveFile(App& a);
    static void check(App& a);               ///< compiles it, for the marks
    static bool tick(App& a, double wall);   ///< true: its picture must be drawn again
    static void act(App& a, const std::string& key);
    static bool key(App& a, int k, Mods m, bool alt);
    static void character(App& a, unsigned c);
    static void down(App& a, MouseButton b, float x, float y, Mods m, bool twice);
    static void move(App& a, float x, float y);
    static void up(App& a);
    static void wheel(App& a, float x, float y, double notches, Mods m);
    static void resize(App& a, float w, float h);
    static bool overText(const App& a);      ///< the mouse is over the text: the cursor of text
    // Used among its files.
    static void show(CodeEditor& e);         ///< the caret into view
    static void complete(CodeEditor& e, bool asked);   ///< the list of completions for what is typed
    static void take(CodeEditor& e, const CodeHint& h);
    static void put(CodeEditor& e, const std::string& text);   ///< at the caret, which goes to its ^
    static bool findNext(CodeEditor& e, bool back);
    static void replaceAll(CodeEditor& e);
    static void say(CodeEditor& e, const std::string& text, bool wrong = false);
};

/// Draws the whole window of the editor.
struct StyleCache;
void drawCode(ID2D1RenderTarget& rt, StyleCache& sc, const CodeEditor& e);

}  // namespace ohm
