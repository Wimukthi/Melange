// tests/test_service.cpp - an AI service asked: JSON, addresses, the file of services, the request, the streamed reply.
#include "../src/core/json.h"
#include "../src/core/service.h"
#include "check.h"
#include <fstream>
#include <sstream>
using namespace ohm;
namespace {
bool has(const std::string& s, const std::string& t) { return s.find(t) != std::string::npos; }
std::vector<AiService> shipped() {
    std::ifstream in(std::string(MELANGE_SOURCE) + "/lib/AI services.txt", std::ios::binary); std::ostringstream s; s << in.rdbuf();
    std::vector<std::string> w; auto all = readServices(s.str(), w); for (const auto& x : w) CHECK_MSG(false, x); return all;
}
Datasheet sheet() { Datasheet d; d.name = "A.pdf"; d.bytes = "%PDF-1.4 \xff"; d.pages = { "Page one has \"GBW\" 5 MHz and more", "", "Third page with some text on it" }; return d; }
const AiService* find(const std::vector<AiService>& all, const std::string& n) { for (const auto& s : all) if (s.name == n) return &s; return nullptr; }
AiReply reply(const std::string& speaks, const std::string& all, size_t step) { AiReply r(speaks == "claude"); for (size_t i = 0; i < all.size(); i += step) r.feed(all.data() + i, std::min(step, all.size() - i)); r.finish(); return r; }
}  // namespace

TEST(json_read_and_written) {
    Json j; CHECK(readJson(" {\"a\":[1,-2.5e3,true,null,\"x\\n\\u00b5\\ud83d\\ude00\\\"\"],\"b\":{\"c\":{}}} ", j));
    CHECK(j["a"].items.size() == 5); CHECK(j["a"].at(1).number == -2500 && j["a"].at(2).number == 1 && j["a"].at(3).null()); EQ(j["a"].at(4).text, "x\n\xC2\xB5\xF0\x9F\x98\x80\"");
    CHECK(j["no"]["thing"].at(7).null());
    for (const char* bad : { "", "{", "[1,]", "{\"a\" 1}", "\"open", "\"\\x\"", "\"\\u12\"", "1 2", "tru", "-", "{\"a\":1}x" }) CHECK_MSG(!readJson(bad, j), bad);
    CHECK(!readJson(std::string(100000, '['), j));
    std::string all; for (int c = 1; c < 128; ++c) all += static_cast<char>(c); all += "\xC2\xB5\xE2\x84\xA6";
    CHECK(readJson(jsonString(all), j)); EQ(j.text, all);
    EQ(jsonString("a\xff\xE2\x28z\xC2"), "\"a??(z?\"");
    EQ(base64(""), ""); EQ(base64("f"), "Zg=="); EQ(base64("fo"), "Zm8="); EQ(base64("foo"), "Zm9v"); EQ(base64("\xff\xfe\xfd\x00"), "//79");   // the literal ends at \0
}
TEST(service_addresses) {
    for (const char* ok : { "https://api.anthropic.com/v1/messages", "http://127.0.0.1:8080/v1/chat/completions", "http://localhost:1234", "http://[::1]:80/x", "HTTP://LOCALHOST/x" }) EQ(serviceUrlError(ok), "");
    for (const char* bad : { "", "api.anthropic.com", "ftp://127.0.0.1", "http://api.anthropic.com/v1", "http://127.0.0.1.evil.com/", "http://127.0.0.1@evil.com/", "http://localhost.evil.com", "http://127.1/", "http://192.168.1.5:80", "https://a@b.com", "https://a b.com", "https:///x", "http://1270.0.0.1/", "http://127.0.0.1\\@evil.com/", "https://x.com\r\nA: b" }) CHECK_MSG(!serviceUrlError(bad).empty(), bad);
    EQ(serviceHost("https://API.anthropic.com/v1"), "api.anthropic.com"); EQ(serviceHost("http://127.0.0.1:8080/v1"), "127.0.0.1:8080");
    EQ(serviceUrl(" localhost:1234 "), "http://localhost:1234/v1/chat/completions"); EQ(serviceUrl("http://127.0.0.1:8080/v1/"), "http://127.0.0.1:8080/v1/chat/completions");
    EQ(serviceUrl("ai.example.com"), "https://ai.example.com/v1/chat/completions"); EQ(serviceUrl("http://127.0.0.1:1/own/way"), "http://127.0.0.1:1/own/way");
    EQ(modelsUrl("http://127.0.0.1:8080/v1/chat/completions"), "http://127.0.0.1:8080/v1/models"); EQ(modelsUrl("https://api.anthropic.com/v1/messages"), "https://api.anthropic.com/v1/models");
    CHECK((modelNames("{\"data\":[{\"id\":\"qwen\"},{\"no\":1},{\"id\":\"b\"}]}") == std::vector<std::string>{ "qwen", "b" }) && modelNames("no").empty() && modelNames("[]").empty());
    EQ(serviceUrl("https://openrouter.ai/api/v1"), "https://openrouter.ai/api/v1/chat/completions"); EQ(serviceUrl("https://x.com/v1beta/openai/"), "https://x.com/v1beta/openai/chat/completions"); EQ(serviceUrl("https://proxy.example.com", true), "https://proxy.example.com/v1/messages"); EQ(serviceUrl("https://x.com/v1/messages"), "https://x.com/v1/messages");
    EQ(keyError("sk-ant-abc_123"), ""); CHECK(!keyError("a b c d").empty() && !keyError("abcd\r\nX: y").empty() && !keyError("").empty());
}
TEST(service_file) {
    const auto all = shipped(); CHECK(all.size() == 12);
    for (const AiService& q : all) {   // whole addresses, and a way to a key where one is needed
        CHECK_MSG(q.url.empty() || q.url == serviceUrl(q.url), q.name); CHECK_MSG(!q.keyNeeded || !q.keys.empty(), q.name); CHECK_MSG(q.claude() == (q.name == "Anthropic (Claude)"), q.name);
        CHECK_MSG(q.keyNeeded != (serviceLocal(q.url) || q.url.empty()), q.name);
    }
    CHECK(all[0].models.size() == 2 && all[0].models[0].name == "claude-opus-5-6" && all[0].models[0].priceIn == 4 && all[0].models[0].priceOut == 20 && all[0].models[0].fallback);
    std::vector<std::string> w; const auto two = readServices("text = before\n[A]\nurl=https://a.com/x\nmodel=1\n[B]\nurl=http://b.com/x\n[A]\nurl=https://a.com/y\nmodel=m cheap\nmodel=n fallback\nmodel=o 1 2\nmodel=\nodd=1\n", w);
    CHECK(two.size() == 1 && w.size() == 3); EQ(two[0].url, "https://a.com/y"); CHECK(two[0].models.size() == 3 && two[0].models[0].priceIn == 0 && two[0].models[1].fallback && two[0].models[2].priceOut == 2 && !two[0].models[2].fallback);
}
TEST(service_set_up) {
    const auto all = shipped(); CHECK(configuredService(all, "", "x", "y").name.empty() && configuredService(all, "Gone", "", "").name.empty()); CHECK(has(serviceMissing({}, false), "No AI"));
    AiService s = configuredService(all, "Anthropic (Claude)", "", "claude-sonnet-5-6"); CHECK(s.model.priceIn == 2 && s.model.fallback && s.claude()); CHECK(has(serviceMissing(s, false), "key")); EQ(serviceMissing(s, true), "");
    s = configuredService(all, "Anthropic (Claude)", "", "claude-new"); CHECK(s.model.name == "claude-new" && s.model.priceIn == 0 && !s.model.fallback);
    s = configuredService(all, "Anthropic (Claude)", "https://proxy.example.com/v1/messages", "claude-opus-5-6"); CHECK(s.model.priceIn == 0 && !s.model.fallback && serviceHost(s.url) == "proxy.example.com");
    s = configuredService(all, "OpenAI", "", ""); CHECK(has(serviceMissing(s, true), "model")); s = configuredService(all, "This PC: Ollama", "", ""); EQ(serviceMissing(s, false), "");
    s = configuredService(all, "Another provider", "", "m"); CHECK(has(serviceMissing(s, true), "address")); s = configuredService(all, "Another provider", "http://far.example.com/v1", "m"); CHECK(has(serviceMissing(s, true), "https"));
}
TEST(service_request) {
    const auto shippedOnes = shipped(); const Datasheet d = sheet(); Json j;
    const AiService big1 = configuredService(shippedOnes, "Anthropic (Claude)", "", "claude-opus-5-6"), local = configuredService(shippedOnes, "This PC: llama.cpp", "", "");
    AiAsk q = aiAsk(big1, "Read \"it\"\n", d); CHECK(readJson(askBody(q, q.model), j)); EQ(q.keyHost, "api.anthropic.com");
    CHECK(j["model"].text == "claude-opus-5-6" && j["max_tokens"].number == 64000 && j["stream"].number == 1 && q.fallback && j["fallbacks"].text == "default" && j["thinking"].null());
    CHECK(j["messages"].items.size() == 1); const Json& c = j["messages"].at(0)["content"];
    CHECK(c.at(0)["type"].text == "document" && c.at(0)["source"]["media_type"].text == "application/pdf" && c.at(0)["source"]["data"].text == base64(d.bytes) && c.at(1)["text"].text == "Read \"it\"\n");
    q = aiAsk(big1, "Q", d, "its answer", "put right"); CHECK(readJson(askBody(q, "m"), j)); CHECK(j["messages"].items.size() == 3);
    CHECK(j["messages"].at(1)["role"].text == "assistant" && j["messages"].at(1)["content"].text == "its answer" && j["messages"].at(2)["content"].text == "put right");
    q = aiAsk(local, "Q", d); CHECK(readJson(askBody(q, ""), j) && j["model"].null() && j["fallbacks"].null()); const std::string t = j["messages"].at(0)["content"].text;
    CHECK(has(t, "=== page 1 ===\nPage one has \"GBW\"") && has(t, "=== page 3 ===\nThird") && !has(t, "%PDF"));
    EQ(datasheetError(big1, d), ""); EQ(datasheetError(local, d), ""); CHECK(!datasheetError(big1, {}).empty());
    Datasheet scan = d; scan.pages = { "", "" }; CHECK(datasheetError(big1, scan).empty() && has(datasheetError(local, scan), "no text")); scan.pages.resize(601); CHECK(has(datasheetError(big1, scan), "600"));
    Datasheet big; big.name = "NE5532.pdf"; big.bytes = "x"; big.pages.assign(23, std::string(1700, 'a')); const auto [lo, hi] = askCost(big1, big, 16500);
    CHECK_MSG(lo > 0.1 && lo < 0.3 && hi > 0.4 && hi < 0.8, std::to_string(lo) + " " + std::to_string(hi)); CHECK(askCost(local, big, 16500).second == 0);
    q = aiAsk(big1, "Hello"); CHECK(readJson(askBody(q, q.model), j)); EQ(j["messages"].at(0)["content"].text, "Hello"); q = aiAsk(local, "Hello"); CHECK(readJson(askBody(q, "x"), j)); EQ(j["messages"].at(0)["content"].text, "Hello");   // no datasheet
    AiService old = big1; old.model = { "older" }; q = aiAsk(old, "Q", d); CHECK(readJson(askBody(q, q.model), j) && j["fallbacks"].null() && !q.fallback); q = askModels(big1); CHECK(q.list && q.claude && q.keyHost == "api.anthropic.com");
    EQ(moneyText(0.314), "$0.31"); EQ(moneyText(0.001), "less than a cent");
}
TEST(service_reply) {
    const std::string claude = "event: message_start\r\ndata: {\"type\":\"message_start\",\"message\":{\"model\":\"m\",\"usage\":{\"input_tokens\":100,\"output_tokens\":1}}}\r\n\r\nevent: ping\ndata: {\"type\":\"ping\"}\n\n"
        "data: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"thinking_delta\",\"thinking\":\"hmm\"}}\n\ndata: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"text_delta\",\"text\":\"MELANGE \"}}\n\n"
        "data: {\"type\":\"content_block_start\",\"index\":2,\"content_block\":{\"type\":\"new_thing\"}}\n\ndata: {\"type\":\"content_block_delta\",\"index\":3,\"delta\":{\"type\":\"text_delta\",\"text\":\"\xC2\xB5\\n\"}}\n\n";
    const std::string stop = "data: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"end_turn\"},\"usage\":{\"output_tokens\":50}}\n\ndata: {\"type\":\"message_stop\"}\n\n";
    for (const size_t step : { size_t{ 1 }, size_t{ 7 }, size_t{ 100000 } }) {
        const AiReply r = reply("claude", claude + stop, step); EQ(r.text, "MELANGE \xC2\xB5\n"); EQ(r.error, ""); CHECK(r.tokensIn == 100 && r.tokensOut == 50 && r.thought == 3);
    }
    CHECK(has(reply("claude", claude, 50).error, "broke off")); CHECK(has(reply("claude", "", 1).error, "no answer"));
    CHECK(has(reply("claude", claude + "data: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"max_tokens\"}}\n", 50).error, "cut off"));
    CHECK(has(reply("claude", claude + "data: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"refusal\"}}\n", 50).error, "declined"));
    CHECK(has(reply("claude", claude + "event: error\ndata: {\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":\"Overloaded\"}}\n\n", 50).error, "overloaded"));
    const AiReply c = reply("chat", "data: {\"choices\":[{\"delta\":{\"role\":\"assistant\",\"content\":null}}]}\n\ndata: {\"choices\":[{\"delta\":{\"reasoning_content\":\"abc\"}}]}\n\ndata: {\"choices\":[{\"delta\":{\"content\":\"<think>no</think>yes\"},\"finish_reason\":null}]}\n\n"
        "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}]}\n\ndata: {\"choices\":[],\"usage\":{\"prompt_tokens\":7,\"completion_tokens\":8}}\n\ndata: [DONE]\n\n", 9);
    EQ(c.text, "yes"); EQ(c.error, ""); CHECK(c.thought == 3 && c.tokensIn == 7 && c.tokensOut == 8);
    const AiReply one = reply("chat", "{\"choices\":[{\"message\":{\"content\":\"whole\"},\"finish_reason\":\"stop\"}]}", 5); EQ(one.text, "whole"); EQ(one.error, "");
    CHECK(has(statusText(401, "", false, true), "not accepted") && has(statusText(401, "", true, false), "wants a key") && has(statusText(400, "{\"error\":{\"message\":\"too many tokens\"}}", true, false), "too many tokens"));
    CHECK(has(statusText(400, "[{\"error\":{\"message\":\"API key not valid\"}}]", false, true), "not valid"));
    CHECK(has(statusText(0, "", true, false), "No server") && worthRetrying(529) && worthRetrying(429) && !worthRetrying(400) && !worthRetrying(401) && !worthRetrying(0));
}
