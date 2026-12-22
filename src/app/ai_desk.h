// src/app/ai_desk.h - the AI set up in the settings and how trying it goes; the component editor's page for an AI: the
// datasheet, and a question under way.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "../core/service.h"

namespace ohm {

/// Beside the settings aiProvider, aiAddress and aiModel (settings.h).
struct AiSetup {
    bool looked = false;                        ///< the file of providers was read
    std::vector<AiService> providers;
    bool keyKept = false;                       ///< Windows has a key for the one set up
    int run = 0;                                ///< a test or a list of models under way, 0 for none
    bool listing = false;                       ///< ... the list
    std::string says;                           ///< what came of it
    bool bad = false;
    std::vector<std::string> models;            ///< its list
    std::string find;                           ///< only those with this in the name are shown
};

struct AiDesk {
    std::shared_ptr<const Datasheet> sheet;
    int confirm = 0;                            ///< asks before it sends: 1 the question, 2 a correction
    int run = 0;                                ///< the question under way, 0 for none
    AiService asked;                            ///< ... who is asked
    double seconds = 0;                         ///< ... for how long
    size_t letters = 0;                         ///< ... written so far
    std::string error;                          ///< why there is no answer
};

/// What the host reports of a question (Host::askAi) as it goes on.
struct AiNews {
    int run = 0;
    bool done = false;
    double seconds = 0;
    size_t letters = 0;
    std::string text, error;                    ///< when it is done
    double tokensIn = 0, tokensOut = 0;
};

}  // namespace ohm
