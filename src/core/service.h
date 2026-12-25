// src/core/service.h - an AI service, or a model on this computer, asked for something: the providers there are (lib/AI
// services.txt), the one the person set up in Settings, what is sent, and the reply read as it comes.  Whatever wants an
// AI uses configuredService and aiAsk; the network itself is src/app/window_ai.cpp.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace ohm {

struct AiModel {
    std::string name;
    double priceIn = 0, priceOut = 0;           ///< dollars for a million tokens, 0 when not known
    bool fallback = false;                      ///< the service may let another model answer what it declines
};
struct AiService {
    std::string name, url, keys, about;
    bool keyNeeded = false;
    std::vector<AiModel> models;                ///< to suggest
    AiModel model;                              ///< the one to ask; without a name, the first the server offers
    bool claude() const;                        ///< Anthropic's Messages API, else "chat completions"
};
/// Those of the file; of two with one name the later one.  What cannot be used is a warning.
std::vector<AiService> readServices(const std::string& file, std::vector<std::string>& warnings);
/// The one set up: of that name, with the person's address and model.  Its url is empty when none is set up.
AiService configuredService(const std::vector<AiService>& all, const std::string& name, const std::string& address, const std::string& model);
/// What is still to be set before it can be asked, "" for nothing.
std::string serviceMissing(const AiService& s, bool keyKept);

/// "api.anthropic.com", "127.0.0.1:8080"; "" when it is no address.  The key belongs to it.
std::string serviceHost(const std::string& url);
bool serviceLocal(const std::string& url);          ///< on this computer
/// Why nothing may be sent there, "" when it may: only https, or http to this computer.
std::string serviceUrlError(const std::string& url);
/// An address as a person types it, made whole: "localhost:1234" is http://localhost:1234/v1/chat/completions.
std::string serviceUrl(const std::string& typed, bool claude = false);
std::string modelsUrl(const std::string& url);      ///< where it lists its models
std::vector<std::string> modelNames(const std::string& body);    ///< of that list
/// Why this cannot be a key, "" when it can.
std::string keyError(const std::string& key);

struct Datasheet {
    std::string name;                           ///< the file's, without its folder
    std::string bytes;
    std::vector<std::string> pages;             ///< their text
    std::string error;                          ///< why it cannot be read
    bool has() const { return !bytes.empty(); }
    bool hasText() const;
};
/// Why this service cannot have it, "" when it can.
std::string datasheetError(const AiService& s, const Datasheet& d);
/// About how many tokens a question with it has, at least and at most, and what it costs in dollars.
std::pair<double, double> askTokens(const AiService& s, const Datasheet& d, size_t questionLetters);
std::pair<double, double> askCost(const AiService& s, const Datasheet& d, size_t questionLetters);
std::string moneyText(double dollars);

/// What to send, whole but for the model (askBody) and the key.
struct AiAsk {
    std::string url, model, rest;
    bool claude = false, fallback = false;
    std::string keyHost;                        ///< the key kept for it goes along, if there is one
    bool list = false;                          ///< no question: the text that comes back is its list of models
};
/// The question, with a datasheet if there is one.  `answer` and `correction`: a second round, after its first answer.
AiAsk aiAsk(const AiService& s, const std::string& question, const Datasheet& d = {}, const std::string& answer = "", const std::string& correction = "");
/// A talk: the person's words, the answer, the person's ... of which the last is the question.
AiAsk aiAsk(const AiService& s, const std::vector<std::string>& turns);
AiAsk askModels(const AiService& s);
std::string askBody(const AiAsk& q, const std::string& model);

/// The reply, fed piece by piece as it comes.
class AiReply {
public:
    explicit AiReply(bool claude) : claude_(claude) {}
    void feed(const char* bytes, size_t n);
    void finish();                              ///< there is no more
    std::string text;                           ///< the answer so far
    std::string error;                          ///< why it is no whole answer
    size_t thought = 0;                         ///< letters it only thought
    double tokensIn = 0, tokensOut = 0;
private:
    void line(const std::string& l);
    void event(const std::string& data);
    std::string buffer_, raw_, stop_;
    bool claude_ = false, events_ = false;
};
/// What an HTTP status that is not 200 means, with the service's own words when they help.
std::string statusText(int status, const std::string& body, bool local, bool keySent);
bool worthRetrying(int status);

}  // namespace ohm
