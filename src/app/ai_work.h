// src/app/ai_work.h - what an AI that is set up (app_ai_setup.cpp) can do in Melange beside filling in a component: the
// entries of the menu AI, each a page of the right panel (page.h) with the topic "ai:KEY".  A feature is a small table of
// functions in its own file (ai_ask.cpp, ai_fix.cpp ...) with its state in its own header.  Everything they share is
// here: asking (with the person's yes before anything leaves the computer), what the page says meanwhile, the circuit in
// words, changes of values taken from an answer, and trying a circuit out in the background.
#pragma once
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../core/jobs.h"
#include "../core/schematic.h"
#include "ai_desk.h"
#include "engine.h"

namespace ohm {

class App;
class Editor;
struct EditHelp;
struct PageRows;
struct UiState;

/// The one question of these features that is waiting for a yes, or under way.
struct AiWork {
    std::string feature;                        ///< whose it is, "" for none yet
    std::vector<std::string> turns;             ///< what is sent: the person's, the AI's, the person's ...
    bool confirm = false;                       ///< asks before it sends
    std::string agreed;                         ///< the host that may be asked without asking the person again, until Melange closes
    int run = 0;                                ///< the question under way, 0 for none
    AiService asked;
    double seconds = 0;
    size_t letters = 0;                         ///< written so far
    std::string error;                          ///< why there is no answer
    std::string paid;                           ///< "It cost about $0.01.", "" when not known
};

/// One thing the AI can do.  All functions but page may be null.
struct AiFeature {
    const char* key;                            ///< "ask": its topic is "ai:ask", its commands begin with "ai:ask|"
    const char* title;                          ///< the page's heading
    const char* menu;                           ///< the menu's entry
    const char* says;                           ///< in a few words, what for
    /// The page below its heading.  Rows whose cmd is "ai:KEY|what" come back to command, a box with the edit text
    /// "ai:KEY|what" to box and typed.  aiStatus shows the question's state where the page wants it.
    void (*page)(PageRows& p, const UiState& s, const Editor& e, const Engine& g);
    void (*command)(App& a, const std::string& what);
    /// What the edit box of the page explains, and the text it begins with; false: no such box.
    bool (*box)(const App& a, const std::string& what, EditHelp& help, std::string& now);
    void (*typed)(App& a, const std::string& what, const std::string& text);
    void (*answer)(App& a, const std::string& text);   ///< the AI's, whole
    void (*opened)(App& a);                     ///< the page was opened from the menu or a button
    void (*tick)(App& a);                       ///< each frame: a trial that is done
    void (*fresh)(App& a);                      ///< another document was opened
    void (*wait)(App& a);                       ///< waits for its trials and takes them (tests, pictures)
};
/// All of them, in the menu's order (ai_features.cpp).
const std::vector<AiFeature>& aiFeatures();
const AiFeature* aiFeature(const std::string& key);

/// Can the AI be asked: one is set up, with a key where it needs one.
bool aiThere(const UiState& s);

/// A service's state on a page: the yes it needs with what is sent and to whom, the seconds it takes with Stop, or why
/// there is no answer.  True: the page has no other button to ask now (a yes is awaited, a question is under way, or no AI is set up).
bool aiStatus(PageRows& p, const UiState& s, const char* feature);

/// Asks, for that feature: at once when the service is on this computer or was agreed to, else after a yes on the page.
/// False: it cannot be asked, and a red message says why.
bool aiStart(App& a, const char* feature, std::vector<std::string> turns);

/// The question's words: the section "=== NAME" of lib/AI KEY.txt with [ABOUT] (lib/AI about.txt) and the given words
/// in square brackets put in.  "" and a red message when the file is not there.
std::string aiWords(App& a, const char* key, const std::string& section, const std::vector<std::pair<std::string, std::string>>& put = {});

/// The circuit in words, for the AI: every part with its nets and values, the probes' readings, the messages, what is
/// selected.  No file names and no folders.
std::string aiCircuit(App& a);

/// Values that an answer sets: its lines "SET R1 value = 4.7k" (the field by its key or its label), wherever they are.
struct AiChange {
    std::string part, field, value;
    std::string was;                            ///< what it is now
    std::string label;                          ///< the field's, for people
    std::string error;                          ///< why it cannot be, "" when it can
};
std::vector<AiChange> aiChanges(const std::string& answer);
/// The document with them; fills in was, label and error of each.  Those with an error are left out.
Schematic aiChanged(const Editor& e, std::vector<AiChange>& changes);
/// The answer without the lines that aiChanges reads, for people.
std::string aiProse(const std::string& answer);

/// The document becomes this one, in one undo step, and runs; `said`: a line for the status bar.
void aiAdopt(App& a, Schematic s, const std::string& said);

/// What a circuit does: its probes after `divs` divisions of its time base (or as far as it gets in 4 seconds). As many
/// as 40, because then the start has left the scope's memory: with fewer it may still show an older edge.
struct AiReading {
    std::string probe, of;                      ///< of: the part whose current it is, "" for a voltage
    Measurement m;
};
struct AiTrial {
    std::string error;
    std::vector<std::string> warnings;
    std::vector<AiReading> readings;
    double seconds = 0;                         ///< of circuit time
    std::vector<MicroStatus> micros;            ///< the microcontrollers at its end
};
AiTrial aiTry(const Schematic& s, const std::atomic<bool>* cancel, int divs = 40);
Job<AiTrial> aiTryLater(App& a, Schematic s, int divs = 40);   ///< in the background
/// For work of a feature's own in the background: submit<R>(pool, fn, wake), as aiTryLater does.
struct AiBack {
    JobPool& pool;
    std::function<void()> wake;
};
AiBack aiBack(App& a);
Job<bool> aiLater(App& a, std::function<void(const RunControl&)> work);   ///< any other work there; its result where it puts it
std::string aiReadingText(const AiReading& r);  ///< "P1: -4.9 V to 5 V, mean 12 mV, 1 kHz"

}  // namespace ohm
