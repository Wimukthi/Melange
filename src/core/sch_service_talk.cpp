// src/core/sch_service_talk.cpp - service.h: the request in the words of the service, and its reply, which comes as
// server-sent events ("data: {...}" lines).
#include "service.h"

#include <algorithm>

#include "json.h"

namespace ohm {

namespace {

std::string turn(const char* role, const std::string& content) { return std::string("{\"role\":\"") + role + "\",\"content\":" + content + "}"; }

std::string shortened(std::string t, size_t most) {
    for (char& c : t)
        if (static_cast<unsigned char>(c) < 32) c = ' ';
    if (t.size() <= most) return t;
    size_t n = most;
    while (n > 0 && (static_cast<unsigned char>(t[n]) & 0xC0) == 0x80) --n;
    return t.substr(0, n) + "...";
}

}  // namespace

namespace {

AiAsk begun(const AiService& s) {
    AiAsk q;
    q.url = s.url;
    q.claude = s.claude();
    q.fallback = q.claude && s.model.fallback;
    q.model = s.model.name;
    q.keyHost = serviceHost(s.url);
    return q;
}

/// The request around the turns.
std::string around(const AiService& s, const AiAsk& q, const std::string& turns) {
    if (q.claude)   // when its safety check declines by mistake, the service asks another model by itself
        return std::string("\"max_tokens\":64000,\"stream\":true,") + (q.fallback ? "\"fallbacks\":\"default\"," : "") + turns;
    return std::string("\"stream\":true,") + (s.model.priceIn > 0 ? "\"stream_options\":{\"include_usage\":true}," : "") + turns;
}

}  // namespace

AiAsk aiAsk(const AiService& s, const std::vector<std::string>& talk) {
    AiAsk q = begun(s);
    std::string turns;
    for (size_t k = 0; k < talk.size(); ++k) turns += (k > 0 ? "," : "") + turn(k % 2 == 0 ? "user" : "assistant", jsonString(talk[k]));
    q.rest = around(s, q, "\"messages\":[" + turns + "]");
    return q;
}

AiAsk aiAsk(const AiService& s, const std::string& question, const Datasheet& d, const std::string& answer, const std::string& correction) {
    AiAsk q = begun(s);
    std::string first;
    if (!d.has()) {
        first = jsonString(question);
    } else if (q.claude) {
        first = "[{\"type\":\"document\",\"source\":{\"type\":\"base64\",\"media_type\":\"application/pdf\",\"data\":\"" + base64(d.bytes) + "\"}},{\"type\":\"text\",\"text\":" + jsonString(question) + "}]";
    } else {
        std::string text = question + "\nThe text of the datasheet follows, page by page; its tables have lost their lines and columns.\n";
        for (size_t k = 0; k < d.pages.size(); ++k) text += "\n=== page " + std::to_string(k + 1) + " ===\n" + d.pages[k] + "\n";
        first = jsonString(text);
    }
    std::string turns = "\"messages\":[" + turn("user", first);
    if (!correction.empty()) turns += "," + turn("assistant", jsonString(answer)) + "," + turn("user", jsonString(correction));
    turns += "]";
    q.rest = around(s, q, turns);
    return q;
}

AiAsk askModels(const AiService& s) {
    AiAsk q;
    q.url = s.url;
    q.claude = s.claude();
    q.keyHost = serviceHost(s.url);
    q.list = true;
    return q;
}

std::string askBody(const AiAsk& q, const std::string& model) { return "{" + (model.empty() ? std::string() : "\"model\":" + jsonString(model) + ",") + q.rest + "}"; }

void AiReply::feed(const char* bytes, size_t n) {
    if (!events_ && raw_.size() < 4000000) raw_.append(bytes, n);
    buffer_.append(bytes, n);
    size_t from = 0;
    for (size_t at; (at = buffer_.find('\n', from)) != std::string::npos; from = at + 1) line(buffer_.substr(from, at - from));
    buffer_.erase(0, from);
}

void AiReply::line(const std::string& l) {
    if (l.rfind("data:", 0) != 0) return;
    events_ = true;
    std::string data = l.substr(5);
    while (!data.empty() && (data.back() == '\r' || data.back() == ' ')) data.pop_back();
    while (!data.empty() && data.front() == ' ') data.erase(0, 1);
    if (!data.empty() && data != "[DONE]") event(data);
}

void AiReply::event(const std::string& data) {
    Json j;
    if (!readJson(data, j)) return;
    if (const Json& e = j["error"]; !e.null()) {
        const std::string words = e.kind == Json::Kind::String ? e.text : e["message"].text;
        error = e["type"].text == "overloaded_error" ? "The service is overloaded right now. Try again in a minute." : "The service stopped with an error: " + shortened(words, 200);
        return;
    }
    if (claude_) {
        const std::string& type = j["type"].text;
        const Json& u = type == "message_start" ? j["message"]["usage"] : j["usage"];
        if (!u["input_tokens"].null()) tokensIn = u["input_tokens"].number;
        if (!u["output_tokens"].null()) tokensOut = u["output_tokens"].number;
        if (type == "content_block_delta") text += j["delta"]["text"].text, thought += j["delta"]["thinking"].text.size();
        else if (type == "message_delta" && !j["delta"]["stop_reason"].text.empty()) stop_ = j["delta"]["stop_reason"].text;
        return;
    }
    if (const Json& u = j["usage"]; !u.null()) tokensIn = u["prompt_tokens"].number, tokensOut = u["completion_tokens"].number;
    const Json& c = j["choices"].at(0);
    const Json& m = c["delta"].null() ? c["message"] : c["delta"];
    text += m["content"].text;
    thought += m["reasoning_content"].text.size() + m["reasoning"].text.size();
    if (!c["finish_reason"].text.empty()) stop_ = c["finish_reason"].text;
}

void AiReply::finish() {
    if (!buffer_.empty()) line(buffer_), buffer_.clear();
    if (!events_) event(raw_);   // a server that sent it in one piece
    for (size_t at; (at = text.find("<think>")) != std::string::npos;) {   // thoughts among the words
        const size_t end = text.find("</think>", at);
        if (end == std::string::npos) text.erase(at);
        else text.erase(at, end + 8 - at);
    }
    if (!error.empty()) return;
    if (stop_ == "refusal" || stop_ == "content_filter") error = "The service declined to answer this question.";
    else if (stop_ == "max_tokens" || stop_ == "length" || stop_ == "model_context_window_exceeded") error = "The answer was cut off: it became too long for this model.";
    else if (stop_.empty() && text.empty()) error = "The service sent no answer.";
    else if (stop_.empty()) error = "The connection broke off before the answer was complete.";
    else if (text.empty()) error = "The answer was empty.";
}

bool worthRetrying(int status) { return status == 408 || status == 409 || status == 429 || status >= 500; }

std::string statusText(int status, const std::string& body, bool local, bool keySent) {
    Json j;
    std::string words;
    if (readJson(body, j)) {
        const Json& e = j["error"].null() ? j.at(0)["error"] : j["error"];   // some send a list of one
        words = e.kind == Json::Kind::String ? e.text : e["message"].text;
        if (words.empty()) words = j["message"].text;
    }
    const std::string said = words.empty() ? "." : ": " + shortened(words, 240);
    if (status == 0) return local ? "No server answers at this address. Start it, and check the address." : "The service cannot be reached. Is this computer connected to the internet?";
    if (status == 401) return keySent ? "The key was not accepted. Copy it again from where you got it." : "It wants a key: enter it in Settings, on the page AI.";
    if (status == 402) return "The account of this key has no credit left" + said;
    if (status == 403) return "This key may not do that" + said;
    if (status == 404) return local ? "There is a server, but it does not know this address or model" + said : "The service does not know this model" + said;
    if (status == 413) return "The datasheet is too large for the service.";
    if (status == 429) return "The service has been asked too often, or a spending limit is reached" + said;
    if (status == 503 && local) return "The server is not ready: it may still be loading its model.";
    if (status == 529) return "The service is overloaded right now. Try again in a minute.";
    if (status >= 500) return "The service has a problem of its own (error " + std::to_string(status) + "). Try again in a minute.";
    if (status >= 300 && status < 400) return "The address leads to another one. Melange does not follow it, as your key would go along.";
    return "The service did not take the question (error " + std::to_string(status) + ")" + said;
}

}  // namespace ohm
