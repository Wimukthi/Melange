// src/core/service.h - asking an AI service, or a model on this computer, for a component: who there is (lib/AI
// services.txt), what is sent, and the reply read as it comes.  The network itself is src/app/window_ai.cpp.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace ohm {

struct AiService {
    std::string name, url, speaks = "chat", model, effort, keys, about;
    bool keyNeeded = false;
    bool address = false;                       ///< the person says where it is
    double priceIn = 0, priceOut = 0;           ///< dollars for a million tokens
};
/// Those of the file; of two with one name the later one.  What cannot be used is a warning.
std::vector<AiService> readServices(const std::string& file, std::vector<std::string>& warnings);

/// "api.anthropic.com", "127.0.0.1:8080"; "" when it is no address.  The key belongs to it.
std::string serviceHost(const std::string& url);
bool serviceLocal(const std::string& url);          ///< on this computer
/// Why nothing may be sent there, "" when it may: only https, or http to this computer.
std::string serviceUrlError(const std::string& url);
/// An address as a person types it, made whole: "localhost:1234" is http://localhost:1234/v1/chat/completions.
std::string serviceUrl(const std::string& typed);
std::string modelsUrl(const std::string& url);      ///< where a "chat" server lists its models
std::string firstModel(const std::string& body);    ///< of that list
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
/// About what asking costs, in dollars: at least, at most.
std::pair<double, double> askCost(const AiService& s, const Datasheet& d, size_t questionLetters);
std::string moneyText(double dollars);

/// What to send, whole but for the model (askBody) and the key.
struct AiAsk {
    std::string url, speaks, model, rest;
    std::string keyHost;                        ///< the key kept for it goes along, if there is one
};
/// `answer` and `correction`: a second round, after its first answer.
AiAsk aiAsk(const AiService& s, const std::string& url, const std::string& question, const Datasheet& d, const std::string& answer = "", const std::string& correction = "");
std::string askBody(const AiAsk& q, const std::string& model);

/// The reply, fed piece by piece as it comes.
class AiReply {
public:
    explicit AiReply(std::string speaks) : speaks_(std::move(speaks)) {}
    void feed(const char* bytes, size_t n);
    void finish();                              ///< there is no more
    std::string text;                           ///< the answer so far
    std::string error;                          ///< why it is no whole answer
    size_t thought = 0;                         ///< letters it only thought
    double tokensIn = 0, tokensOut = 0;
private:
    void line(const std::string& l);
    void event(const std::string& data);
    std::string speaks_, buffer_, raw_, stop_;
    bool events_ = false;
};
/// What an HTTP status that is not 200 means, with the service's own words when they help.
std::string statusText(int status, const std::string& body, bool local, bool keySent);
bool worthRetrying(int status);

}  // namespace ohm
