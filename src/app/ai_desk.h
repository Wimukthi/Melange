// src/app/ai_desk.h - the component editor's page for an AI: who is asked, the datasheet, and a question under way.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "../core/service.h"

namespace ohm {

struct AiDesk {
    bool looked = false;                        ///< the services were read
    std::vector<AiService> services;
    int which = -1;                             ///< of services; -1: any chat, by copy and paste
    std::string url;                            ///< the chosen one's
    bool keyKept = false;                       ///< Windows has a key for it
    std::shared_ptr<const Datasheet> sheet;
    int confirm = 0;                            ///< asks before it sends: 1 the question, 2 a correction
    int run = 0;                                ///< the question under way, 0 for none
    double seconds = 0;                         ///< ... for how long
    size_t letters = 0;                         ///< ... written so far
    std::string error;                          ///< why there is no answer
    const AiService* service() const { return which >= 0 && which < static_cast<int>(services.size()) ? &services[static_cast<size_t>(which)] : nullptr; }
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
