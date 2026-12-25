// src/core/answer.h - a component filled in by an AI chat: the question that a person copies into it, and its answer read
// back.  The words of the question are a file, lib/AI question.txt.
#pragma once
#include <string>
#include <vector>
#include "kind.h"

namespace ohm {

/// The question about a part, made of the file's text; `kind`: only that kind is asked for, "" any.
std::string aiQuestion(const std::string& file, const std::string& part, const std::string& kind);
/// The follow-up that names what is wrong.
std::string aiCorrection(const std::string& file, const std::vector<std::string>& problems);

/// What stands under "=== name" in a file of words for an AI.
std::string aiSection(const std::string& file, const std::string& name);

struct AiAnswer {
    std::string error;                              ///< why it is not an answer, "" when it is one
    std::string kind, name, note, remark;
    std::string model;                              ///< the SPICE text, when no kind fits
    std::map<std::string, GivenValue> given;        ///< only what can be used; page "guess" marks a guess
    std::vector<std::string> left;                  ///< values it says are not given
    std::vector<std::pair<std::string, std::string>> pins;   ///< name, number
    std::vector<std::string> problems;              ///< lines that cannot be used, and why
};
/// Is this text an answer (or the question itself) and not a SPICE model?
bool looksLikeAnswer(const std::string& text);
/// Reads it however the chat dressed it up: the whole message, code fences, bullets, bold type.
AiAnswer readAnswer(const std::string& text);
/// The pins' numbers onto the symbol; two of one name become "4/11".
void numberPins(ComponentDraft& d, const std::vector<std::pair<std::string, std::string>>& pins);

}  // namespace ohm
