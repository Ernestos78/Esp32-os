// Host tests + fuzz for the request-body decoders (webparams.h).
//
// This is the code that turns a POST body into settings (WiFi, API keys, camera
// mode, chat text), so a wrong answer writes the wrong value to NVS. It used to
// live as static functions inside webserver.cpp, where nothing could test it;
// it is a plain header now so the same code can be exercised on the host.
//
// Run under ASan/UBSan (tests/run.sh does) so an out-of-bounds read or signed
// overflow in the parsers fails the build instead of the robot.

#include "webparams.h"
#include <cstdio>
#include <cstring>
#include <string>

using namespace webparams;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static void test_urldec() {
    CHECK(urlDec("") == "");
    CHECK(urlDec("abc") == "abc");
    CHECK(urlDec("a+b") == "a b");
    CHECK(urlDec("%41%42") == "AB");
    CHECK(urlDec("%2B") == "+");                 // encoded plus stays a plus
    CHECK(urlDec("%00x") == "x");                // NUL never truncates the value
    CHECK(urlDec("%4") == "%4");                 // truncated escape is literal
    CHECK(urlDec("%") == "%");
    CHECK(urlDec("a%2") == "a%2");
    CHECK(urlDec("%zz") == "%zz");
    CHECK(urlDec("%%41") == "%A");               // stray % then a valid escape
    CHECK(urlDec("%C3%A9") == "\xC3\xA9");       // UTF-8 passes through
    CHECK(urlDec("100%25") == "100%");
    CHECK(urlDec("key=with%3Dequals") == "key=with=equals");
}

static void test_form() {
    auto f = parseForm("a=1&b=2");
    CHECK(f.size() == 2 && f["a"] == "1" && f["b"] == "2");
    f = parseForm("a=1&a=2");
    CHECK(f["a"] == "2");                        // last wins, as before
    f = parseForm("a=1&");
    CHECK(f.size() == 1 && f["a"] == "1");
    f = parseForm("&&a=1&&");
    CHECK(f.size() == 1 && f["a"] == "1");
    f = parseForm("a");                          // no '=': ignored
    CHECK(f.empty());
    f = parseForm("=v");                         // empty key is still a key
    CHECK(f.size() == 1 && f[""] == "v");
    f = parseForm("na%20me=v%26al");
    CHECK(f["na me"] == "v&al");
    f = parseForm(std::string());                // empty body
    CHECK(f.empty());
}

static void test_json_get() {
    CHECK(jsonGetStr("{\"a\":\"hello\"}", "a") == "hello");
    CHECK(jsonGetStr("{\"a\":\"\"}", "a") == "");
    CHECK(jsonGetStr("{\"a\":\"x\",\"b\":\"y\"}", "b") == "y");
    CHECK(jsonGetStr("{}", "a") == "");
    CHECK(jsonGetStr("not json at all", "a") == "");
    CHECK(jsonGetStr("{\"a\" : \"spaced\"}", "a") == "spaced");
    // escapes
    CHECK(jsonGetStr("{\"a\":\"q\\\"q\"}", "a") == "q\"q");
    CHECK(jsonGetStr("{\"a\":\"back\\\\slash\"}", "a") == "back\\slash");
    CHECK(jsonGetStr("{\"a\":\"one\\ntwo\"}", "a") == "one two");   // whitespace -> space
    CHECK(jsonGetStr("{\"a\":\"\\u0041\\u00e9\"}", "a") == "A\xC3\xA9");
    CHECK(jsonGetStr("{\"a\":\"\\ud83d\\ude00\"}", "a") == "\xF0\x9F\x98\x80");  // surrogate pair
    CHECK(jsonGetStr("{\"a\":\"\\uZZZZ\"}", "a") == "uZZZZ");       // invalid: literal 'u'
    CHECK(jsonGetStr("{\"a\":\"\\u12\"}", "a") == "u12");           // too short
    // a key that only appears escaped inside another value must not match
    CHECK(jsonGetStr("{\"msg\":\"say \\\"a\\\":\\\"spoofed\\\"\"}", "a") == "");
    // the first real key wins over a later decoy
    CHECK(jsonGetStr("{\"a\":\"first\",\"note\":\"\\\"a\\\":\\\"decoy\\\"\"}", "a") == "first");
    // keys that share a prefix are distinct
    CHECK(jsonGetStr("{\"a\":\"1\",\"ab\":\"2\"}", "ab") == "2");
    CHECK(jsonGetStr("{\"ab\":\"2\",\"a\":\"1\"}", "a") == "1");
    // unterminated value: reads to the end instead of running away
    CHECK(jsonGetStr("{\"a\":\"open", "a") == "open");
}

static void test_param_precedence() {
    // a JSON body must never be parsed as a form, or a value could spoof a param
    CHECK(getParam("{\"msg\":\"x&mode=2\"}", "mode") == "");
    CHECK(getIntParam("{\"msg\":\"x&mode=2\"}", "mode", 7) == 7);
    CHECK(getParam("msg=x&mode=2", "mode") == "2");        // real form still works
    CHECK(getParam("{\"text\":\"hi\"}", "text") == "hi");
    CHECK(getParam("{\"text\":\"\",\"mood\":\"sad\"}", "mood") == "sad");
    CHECK(getParam("text=hi", "text") == "hi");
    CHECK(getParam("", "text") == "");

    // a JSON number must be a whole number for an integer setting: the digits
    // have to run into a delimiter, so 12.5 does not become 12
    CHECK(getIntParam("{\"bright\":12.5}", "bright", 75) == 75);
    CHECK(getIntParam("{\"bright\":8.5e1}", "bright", 75) == 75);
    CHECK(getIntParam("{\"bright\":\"12.5\"}", "bright", 75) == 75);
    CHECK(getIntParam("{\"bright\":85}", "bright", 75) == 85);
    CHECK(getIntParam("{\"bright\":85,\"x\":1}", "bright", 75) == 85);
    CHECK(getFloatParam("{\"x\":1.5}", "x", 0.0f) == 1.5f);
    CHECK(getFloatParam("{\"x\":1.5e1}", "x", 0.0f) == 15.0f);
    CHECK(getFloatParam("{\"x\":\"1.5junk\"}", "x", 9.0f) == 9.0f);

    CHECK(getIntParam("{\"mode\":2}", "mode", -1) == 2);
    CHECK(getIntParam("{\"mode\":\"2\"}", "mode", -1) == 2);
    CHECK(getIntParam("{\"mode\":-1}", "mode", 99) == -1);
    CHECK(getIntParam("{\"mode\":\"abc\"}", "mode", 5) == 5);
    CHECK(getIntParam("mode=3", "mode", -1) == 3);
    CHECK(getIntParam("mode=", "mode", -1) == -1);

    CHECK(getBoolParam("{\"v\":true}", "v", false));
    CHECK(!getBoolParam("{\"v\":false}", "v", true));
    CHECK(getBoolParam("{\"v\":1}", "v", false));
    CHECK(!getBoolParam("{\"v\":0}", "v", true));
    CHECK(getBoolParam("v=on", "v", false));
    CHECK(!getBoolParam("v=off", "v", true));
    CHECK(getBoolParam("nope", "v", true) == true);        // fallback kept

    CHECK(getFloatParam("{\"x\":1.5}", "x", 0.0f) > 1.49f);
    CHECK(getFloatParam("{\"x\":-0.25}", "x", 0.0f) < -0.24f);
    CHECK(getInt64Param("{\"t\":1234567890123}", "t", 0) == 1234567890123LL);
}

/* Deterministic fuzz: xorshift32 so a failure is reproducible from the seed in
   the message. Nothing here asserts meaning — it only has to stay within bounds,
   never crash and never read past the buffer (ASan/UBSan turn that into a fail). */
static void test_fuzz() {
    uint32_t state = 0x12345678u;
    auto rnd = [&state]() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    };
    static const char ALPHA[] = "abc012{}[]\":,=&%+\\u \n\t-_.yes";
    const size_t alphaN = sizeof(ALPHA) - 1;
    const char *keys[] = {"a", "mode", "text", "mood", "", "cam_mode", "id"};
    std::string body;
    for (int iter = 0; iter < 20000; iter++) {
        body.clear();
        size_t n = rnd() % 160;
        for (size_t i = 0; i < n; i++) body.push_back(ALPHA[rnd() % alphaN]);
        const char *k = keys[rnd() % (sizeof(keys) / sizeof(keys[0]))];
        (void)urlDec(body);
        (void)parseForm(body);
        (void)bodyIsJson(body);
        (void)jsonGetStr(body, k);
        (void)getParam(body, k);
        (void)getIntParam(body, k, 0);
        (void)getBoolParam(body, k, false);
        (void)getFloatParam(body, k, 0.0f);
        (void)getInt64Param(body, k, 0);
    }
    CHECK(true);   // reaching here without a sanitizer report is the assertion
}

int main() {
    test_urldec();
    test_form();
    test_json_get();
    test_param_precedence();
    test_fuzz();
    printf(fails ? "test_webparams: %d FAILURES\n" : "test_webparams: ALL OK\n", fails);
    return fails ? 1 : 0;
}
