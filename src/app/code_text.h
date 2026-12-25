// src/app/code_text.h - the text of the program editor (code_editor.h): its lines, the caret and the selection, and all
// that typing does to them - indentation, brackets that close themselves, undo.  No window and no chip in here.
#pragma once
#include <string>
#include <vector>

namespace ohm {

/// A place in the text: the line and the byte in it, both from 0.  Always at the start of a character.
struct CodePos {
    int line = 0, col = 0;
    bool operator==(const CodePos& o) const { return line == o.line && col == o.col; }
    bool operator!=(const CodePos& o) const { return !(*this == o); }
    bool operator<(const CodePos& o) const { return line != o.line ? line < o.line : col < o.col; }
};

class CodeText {
public:
    static constexpr int kIndent = 2;        ///< blanks for a step, as Arduino's programs have them

    CodeText() : lines_(1) {}
    void set(const std::string& text);       ///< a new text: no undo, the caret at its start; tabs become blanks
    std::string text() const;                ///< the lines with \n between them
    const std::vector<std::string>& lines() const { return lines_; }
    const std::string& line(int k) const { return lines_[static_cast<size_t>(k)]; }
    int count() const { return static_cast<int>(lines_.size()); }
    int revision() const { return revision_; }   ///< grows with every change of the text

    CodePos caret, anchor;                   ///< the selection is between them
    bool selected() const { return caret != anchor; }
    CodePos from() const { return caret < anchor ? caret : anchor; }
    CodePos to() const { return caret < anchor ? anchor : caret; }
    std::string selection() const;
    std::string between(CodePos a, CodePos b) const;
    CodePos clamped(CodePos p) const;
    void go(CodePos p, bool select);         ///< the caret there; select: the anchor stays
    void selectAll();
    void selectWord(CodePos at);
    void selectLine(int line);

    enum class Step { Left, Right, Up, Down, WordLeft, WordRight, Home, End, Start, Finish };
    void move(Step s, bool select, int lines = 1);   ///< Up, Down: so many lines
    CodePos after(CodePos p) const;          ///< the next character's place, at a line's end the next line's start
    CodePos before(CodePos p) const;
    /// The word (letters, digits, _) that p is in or at the end of, and where it starts.
    std::string wordAt(CodePos p, CodePos* start = nullptr) const;
    /// The bracket that belongs to the one at p; false when there is none at p or it has no partner.  Those in comments
    /// and texts do not count.
    bool partner(CodePos p, CodePos& other) const;

    // Changes.  Each is one step of undo; letters typed one after another are one together.
    void type(const std::string& s);         ///< a typed character: brackets and quotes close themselves, } goes back a step
    void insert(const std::string& s);       ///< as pasted, in place of the selection
    void enter();                            ///< a new line, as far in as it should be
    void backspace(bool word);
    void erase(bool word);                   ///< the Del key
    void tab(bool back);                     ///< blanks, or the selected lines a step in or out
    void comment();                          ///< // before the selected lines, or away from them
    void duplicate();                        ///< the selection or the line once more
    void moveLines(int by);                  ///< the selected lines up (-1) or down
    void deleteLines();
    void replace(CodePos a, CodePos b, const std::string& s);   ///< a..b becomes s, the caret after it
    void setText(const std::string& text);   ///< another text, which undo takes back

    bool canUndo() const { return at_ > 0; }
    bool canRedo() const { return at_ < static_cast<int>(steps_.size()); }
    void undo();
    void redo();

private:
    /// One change: at `at` the text `was` became `is`; together: with the one before it.
    struct Change {
        CodePos at;
        std::string was, is;
        CodePos caret, anchor;               ///< before it
        CodePos caretAfter, anchorAfter;
        bool together = false, typing = false;
    };
    std::vector<std::string> lines_;
    std::vector<Change> steps_;
    int at_ = 0, revision_ = 0, wanted_ = -1;   ///< wanted_: the column Up and Down aim for

    CodePos splice(CodePos a, CodePos b, const std::string& s);   ///< without undo; the end of s
    void change(CodePos a, CodePos b, const std::string& s, bool typing = false, bool together = false);
    void lineSpan(int& a, int& b) const;     ///< the lines the selection touches
    int indentOf(int line) const;
    bool openAt(CodePos p, std::vector<CodePos>& open) const;    ///< the brackets open there; false: p is in a text or comment
};

/// Characters of UTF-8 up to a byte, and the byte where the n-th begins.
int codeColumns(const std::string& line, int col);
int codeByte(const std::string& line, int column);

}  // namespace ohm
