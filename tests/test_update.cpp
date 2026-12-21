// tests/test_update.cpp - what a release on GitHub says, and the check of a download.
#include "../src/app/beside.h"
#include "../src/app/update.h"
#include "check.h"
using namespace ohm;
TEST(update_versions) {
    CHECK(compareVersions("0.8.0", "v0.8.0") == 0); CHECK(compareVersions("0.8.0", "0.8") == 0); CHECK(compareVersions("0.10.0", "0.9.9") == 1); CHECK(compareVersions("0.8.0", "0.8.0.1") == -1);
    CHECK(compareVersions("", "1") == 0); CHECK(compareVersions("1.2-beta", "1") == 0); CHECK(compareVersions("1.2.3.4.5", "1") == 0); CHECK(compareVersions("1..2", "1") == 0);
    CHECK(validRepository("Wimukthi/Melange") && !validRepository("x") && !validRepository("a/b/c") && !validRepository("a/b?c") && !validRepository("/b") && !validRepository("a/"));
}
TEST(installed_below_program_files) {
    const std::wstring pf = L"C:\\Program Files";
    CHECK(isBelow(L"C:\\Program Files\\Melange\\Melange.exe", pf) && isBelow(L"c:\\PROGRAM files\\M.exe", pf + L"\\"));
    CHECK(!isBelow(L"C:\\Program Files (x86)\\M.exe", pf) && !isBelow(L"D:\\Program Files\\M.exe", pf) && !isBelow(pf, pf) && !isBelow(L"C:\\M.exe", L""));
    CHECK(!programInstalled());   // the build folder
}
TEST(update_release) {
    const std::string head = R"({"url":"u","assets_url":"x","author":{"login":"a"},"tag_name":"v0.9.1","name":"What [is] \"new\"","assets":[)";
    const std::string other = R"({"name":"notes.txt","uploader":{"login":"a"},"digest":"sha256:00","browser_download_url":"https://github.com/Wimukthi/Melange/releases/download/v0.9.1/notes.txt"},)";
    const auto asset = [](const std::string& name, const std::string& url, const std::string& digest) { return R"({"name":")" + name + R"(","uploader":{"login":"]}"},"digest":)" + digest + R"(,"browser_download_url":")" + url + name + R"("})"; };
    const std::string at = "https://github.com/Wimukthi/Melange/releases/download/v0.9.1/", good = "MelangeSetup-0.9.1-x64.exe", sum = R"("sha256:ab")";
    Release r; std::string why;
    CHECK(readRelease(head + other + asset(good, at, sum) + R"(],"body":"tag_name"})", "Wimukthi/Melange", "0.8.0", r, why));
    CHECK(r.version == "0.9.1" && r.file == good && r.url == at + good && r.digest == "sha256:ab");
    CHECK(!readRelease(head + asset(good, at, sum) + "]}", "Wimukthi/Melange", "0.9.1", r, why) && why.empty());
    for (const std::string& bad : { asset("MelangeSetup-..\\\\x.exe", at, sum), asset(good, "https://example.com/", sum), asset(good, at, "null"), asset("Other.exe", at, sum), std::string(), std::string("{") })
        CHECK(!readRelease(head + bad + "]}", "Wimukthi/Melange", "0.8.0", r, why) && !why.empty());
    for (const char* bad : { "", "{}", "[]", "{\"tag_name\":5}", "{\"tag_name\":\"newest\"}", "{\"tag_name\":\"v9" }) CHECK(!readRelease(bad, "a/b", "0.8.0", r, why) && !why.empty());
}
TEST(update_digest) {
    EQ(sha256("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK(digestFits("abc", "SHA256:BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD") && !digestFits("abd", "sha256:ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") && !digestFits("abc", "") && !digestFits("", "sha256:"));
}
