// tests/test_ui_sketch.cpp - sketches from files: a folder with tabs and headers, into the chip that is meant or a new
// Arduino Uno, saved again; and what the editor knows of String and the libraries.
#include "../src/app/app_internal.h"
#include "../src/core/library.h"
#include "../src/core/sch_code.h"
#include "../src/core/sch_sketch.h"
#include "ai_person.h"
#include "check.h"
#include <filesystem>
using namespace ohm;
using aitest::has;

namespace {
const std::string kFolder = std::string(MELANGE_SOURCE) + "/tests/sketches/";
int chips(const App& a) { int n = 0; for (const Part& p : a.ed.doc().parts) n += p.type == Part::Type::Component && microOf(a.ed.doc(), p.comp) != nullptr; return n; }
/// Until the circuit is so far, however long a busy computer takes for it (at most ten times that).
void run(App& a, double seconds) { for (double t = 0; t < 10 * seconds && a.eng.time() < seconds; t += 0.03) a.tick(0.03), CodeDesk::tick(a, 0.03); CodeDesk::tick(a, 1); }
bool offers(CodeEditor& e, const std::string& typed, const std::string& name) {
    const int last = e.text.count() - 1;
    e.text.go({ last, static_cast<int>(e.text.line(last).size()) }, false);
    e.text.insert(typed);
    CodeDesk::complete(e, false);
    bool found = false;
    for (const CodeHint& h : e.found) found = found || h.name == name;
    const bool out = e.list && found;
    e.text.undo();
    return out;
}
}  // namespace

TEST(sketch_folder) {
    const Sketch s = readSketch(kFolder + "Blinker/Report.ino");   // any tab opens the whole sketch
    EQ(s.error, ""); EQ(s.name, "Blinker");
    CHECK(s.files.size() == 5 && s.files[0] == "Blinker.ino");
    CHECK(s.text.find('\r') == std::string::npos && s.text.find("#include \"") == std::string::npos);
    CHECK(s.text.find("kPin = 13") == s.text.rfind("kPin = 13") && s.text.find("kPin = 13") < s.text.find("Lamp lamp(kPin)"));
    CHECK(has(s.text, "// ---- Report.ino ----"));
    const Sketch one = readSketch(kFolder + "servo.ino");           // a folder of single sketches: only that one
    CHECK(one.files.size() == 1 && one.name == "servo");
    CHECK(has(readSketch(kFolder + "nothing.ino").error, "Cannot read nothing.ino"));
    CHECK(isSketch("a/B.INO") && isSketch("x.cpp") && !isSketch("x.ohm") && !isSketch("ino"));
}

TEST(sketch_dropped_on_an_empty_sheet) {
    aitest::Person p;
    CHECK(p.a.load(kFolder + "Blinker/Blinker.ino"));
    CHECK(chips(p.a) == 1);
    CodeEditor& e = p.a.ui.code;
    CHECK(e.open && e.chipName.find("Uno") != std::string::npos);
    CHECK_MSG(has(e.says, "Blinker with ") && has(e.says, " runs in "), e.says);
    run(p.a, 2);
    EQ(p.a.eng.error(), "");
    CHECK_MSG(has(e.status.log, "on\r\noff\r\non"), e.status.log);
    // Another one into the open editor waits for Upload; what was there comes back with Undo.
    const std::string before = e.text.text();
    p.h.sketch = kFolder + "servo.ino";
    CodeDesk::act(p.a, "open");
    CHECK(has(e.text.text(), "Servo.h") && e.changed() && chips(p.a) == 1);
    CodeDesk::act(p.a, "undo");
    EQ(e.text.text(), before);
}

TEST(sketch_into_the_chip_there_is) {
    aitest::Person p;
    const int nano = p.a.ed.place(Part::Type::Component, "X", { 0, 0 }, 0, "Arduino_Nano");
    CHECK(p.a.load(kFolder + "debounce.ino") && chips(p.a) == 1);
    CHECK(has(p.a.ed.doc().parts[static_cast<size_t>(nano)].comp.expr, "ebounce"));
    CodeDesk::close(p.a);
    CHECK(!p.a.load(kFolder + "missing.ino"));
    // Saved, and read again: the same program.
    CHECK(CodeDesk::open(p.a, nano));
    const std::string file = (std::filesystem::temp_directory_path() / "melange-sketch-test.ino").string();
    p.h.sketchTo = file;
    p.a.ui.code.file = "debounce";
    CodeDesk::act(p.a, "saveas");
    EQ(p.h.suggested, "debounce.ino");
    EQ(aitest::fileText(file), p.a.ui.code.text.text());
    EQ(p.a.ui.code.file, "melange-sketch-test");
    std::filesystem::remove(file);
}

TEST(sketch_with_a_mistake_stays_in_the_editor) {
    aitest::Person p;
    CHECK(p.a.load(kFolder + "../sketches-wrong/wire.ino"));
    CodeEditor& e = p.a.ui.code;
    CHECK(e.open && e.wrong && e.changed());
    CHECK_MSG(has(e.says, "Wire.h"), e.says);
}

TEST(sketch_words) {
    aitest::Person p;
    CHECK(p.a.load(kFolder + "servo.ino"));
    CodeEditor& e = p.a.ui.code;
    CHECK(offers(e, "\nmyServo.wri", "writeMicroseconds"));
    CHECK(offers(e, "\nSerial.pars", "Serial.parseInt"));
    CHECK(offers(e, "\nname.toUp", "String.toUpperCase"));
    CHECK(!offers(e, "\ntoUp", "String.toUpperCase") && !offers(e, "\nmyServo.digi", "digitalWrite"));
    CHECK(offers(e, "\n  dtos", "dtostrf"));
    bool comment = false;
    for (const CodeRun& r : e.book->colours("int length = text.length();", comment)) {
        if (r.from == 4) CHECK(r.kind == CodeKind::Plain);
        if (r.from == 18) CHECK(r.kind == CodeKind::Function);
    }
}
