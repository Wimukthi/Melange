// src/app/settings.h - what the person can set (the Settings dialog), the colour schemes, and their files: Melange.ini
// beside the program and schemes\*.ini.  No Windows headers.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ohm {

struct Settings {
    std::string scheme = "Midnight";
    std::map<std::string, uint32_t> colours;   ///< the person's own, over the scheme's (ColourDef::key)
    // Drawing
    double grid = 0;                            ///< 0 dots, 1 lines, 2 crosses, 3 none
    double wireWidth = 2, traceWidth = 1.5;
    double afterglow = 0;                       ///< 0 off, then 0.3, 1, 3 or 10 seconds (afterglowSeconds)
    double scopeValues = 1;                     ///< the numbers of every trace in the table under the scope
    double glow = 0, dots = 1, dotSpeed = 1, voltageColours = 1, showNames = 1, showValues = 1;
    double paletteSize = 0;                     ///< 0 normal, 1 compact, 2 icons only (three columns, no names)
    double exportColours = 0;                   ///< of exported and printed pictures: 0 for paper, 1 as on the screen
    // Editing
    double wheelZoom = 1.15, placeOnce = 0, startWith = 0, backup = 0;   ///< startWith: 0 the example, 1 the last circuit, 2 an empty sheet
    double helpLevel = 0;                       ///< the drawing assistant: HelpLevel (assist.h)
    std::string libraries;                      ///< folders of .lib files, with ; between them
    // Simulation
    double runOnOpen = 1, newStep = 1e-6, newDiv = 1e-3, runsKept = 30;
    // AI: the provider ("" none; lib/AI services.txt), its address and the model.  The key is with Windows, not here
    std::string aiProvider, aiAddress, aiModel;
    // Updates
    double checkUpdates = 1, updateDays = 1;
    std::string repository = "Wimukthi/Melange";
    // Not shown: what was last
    std::string lastFile;
    std::string paletteFolded = "Advanced";   ///< the palette's folded groups, apart by ';'
    std::string recentParts;                    ///< the part types placed last, the latest first, apart by ';'
    std::string tipsTaken, tipsOff;             ///< the assistant's rules: how often each was accepted ("divider=2"), and those never to show
    double aiByHand = 0;                        ///< the last datasheet went to a chat by copy and paste, though an AI is set up
    double updateLast = 0;                      ///< seconds since 1970
    bool operator==(const Settings&) const = default;
};

/// The afterglow's persistence in seconds, 0 for none.
inline double afterglowSeconds(const Settings& s) {
    static const double kSeconds[] = {0, 0.3, 1, 3, 10};
    const int i = s.afterglow < 0 ? 0 : s.afterglow > 4 ? 4 : static_cast<int>(s.afterglow);
    return kSeconds[i];
}

/// One setting: a row of the dialog and a line of the file.
struct SettingDef {
    enum class Kind { Toggle, Choice, Number, Text };
    const char* key;
    const char* page;                           ///< the dialog's page, and the file's section
    const char* label;
    const char* help;
    Kind kind = Kind::Toggle;
    std::vector<const char*> choices;
    double lo = 0, hi = 1, step = 1;            ///< step 0: the wheel doubles and halves
    const char* unit = "";
    double Settings::*num = nullptr;
    std::string Settings::*text = nullptr;
    bool hidden = false;                        ///< in the file only
};
const std::vector<SettingDef>& settingDefs();
const SettingDef* settingDef(const std::string& key);
std::string settingText(const Settings& s, const std::string& key);   ///< as the dialog shows it
/// "key=value" (UTF-8), as the dialog would take it; false when it names no setting or the value does not do.
bool setSettingLine(Settings& s, const std::u8string& line);
bool setSetting(Settings& s, const std::string& key, const std::string& text, std::string& error);
void stepSetting(Settings& s, const std::string& key, int steps);     ///< a toggle flips, a choice goes round, a number steps

/// The settings as the file's text and back; what does not read keeps its value here.  `extra`: the [window] section's
/// lines ("main", "share", ...), kept by the window.
using IniSection = std::map<std::string, std::string>;
using Ini = std::map<std::string, IniSection>;
Ini parseIni(const std::string& text);
std::string formatIni(const Ini& ini);
Ini settingsIni(const Settings& s);
void readSettings(const Ini& ini, Settings& s);

// Colours
struct ColourDef {
    const char* key;
    const char* group;                          ///< Window, Circuit, Graphs
    const char* label;
    uint32_t* value;                            ///< the theme's variable
    uint32_t standard;                          ///< of the built-in scheme
};
const std::vector<ColourDef>& colourDefs();
struct Scheme {
    std::string name;
    std::map<std::string, uint32_t> colours;
};
const std::vector<Scheme>& schemes();           ///< the built-in one first, then those read from files
void addScheme(const Scheme& s);                ///< takes the place of one of its name
/// Every .ini file of the folder; what does not read is a warning.
void readSchemes(const std::string& folder, std::vector<std::string>& warnings);
uint32_t schemeColour(const std::string& scheme, const std::string& key);
void applyTheme(const Settings& s);             ///< the theme's variables
std::string schemeText(const std::string& name);   ///< the colours shown now, as a scheme's file
bool parseColour(const std::string& text, uint32_t& out);   ///< "RRGGBB", "#RRGGBB" or "#RGB"
std::string colourText(uint32_t c);             ///< "RRGGBB"
struct Hsv {
    float h = 0, s = 0, v = 0;                  ///< each 0 to 1
};
Hsv toHsv(uint32_t c);
uint32_t fromHsv(Hsv c);

/// The Settings dialog; the App keeps it.
struct SettingsDialog {
    bool open = false;
    int page = 0;                               ///< of settingPages()
    int top = 0;                                ///< the first colour or row of schemes shown
    std::string colour = "canvas";              ///< the colour chosen on the Colours page
    float hue = 0;                              ///< a grey has none of its own
    int drag = 0;                               ///< 1 in the colour square, 2 in the hue strip
    bool back = false;                          ///< opened from the component editor: that comes back
    bool changed = false;                       ///< since the host was told
};
const std::vector<std::string>& settingPages();

/// What is known about updates; the window keeps it.
struct UpdateState {
    std::string text;                           ///< the sentence of the Updates page
    std::string version;                        ///< "" or the newer one that can be installed
    bool busy = false;
};

}  // namespace ohm
