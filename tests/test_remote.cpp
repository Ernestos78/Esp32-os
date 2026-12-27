// Host tests for remote_core.h: validation, strict JSON, command schema,
// 60 s time window, duplicate-id ring, rate limiter, reply/state writers and
// the read-only remote-chat rule (only the clock is answered locally).
#include "remote_core.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace remote;

static int g_fail = 0;
static int g_checks = 0;

#define CHECK(cond) do { \
  g_checks++; \
  if (!(cond)) { g_fail++; std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static const long long NOW = 1800000000LL;

static bool parseCmd(const std::string &json, Command &out, CmdErr *err = nullptr, long long now = NOW) {
  JMsg m;
  JsonErr je = parseJson(json.data(), json.size(), m);
  if (je != JsonErr::Ok) {
    if (err) *err = CmdErr::BadJson;
    return false;
  }
  return parseCommand(m, now, out, err);
}

static std::string cmdJson(const std::string &fields) {
  return std::string("{\"id\":\"c1\",\"ts\":") + std::to_string(NOW) + "," + fields + "}";
}

static void testValidation() {
  // host
  CHECK(validHost("abc123.s1.eu.hivemq.cloud"));
  CHECK(validHost("broker.example.com"));
  CHECK(validHost("mqtt.local"));
  CHECK(validHost("a-b.c-d.example"));
  CHECK(validHost("host1234"));
  CHECK(!validHost(""));
  CHECK(!validHost("abc"));                         // too short
  CHECK(!validHost("mqtts://broker.example.com"));
  CHECK(!validHost("wss://broker.example.com:8884/mqtt"));
  CHECK(!validHost("broker.example.com/path"));
  CHECK(!validHost("broker.example.com:8883"));
  CHECK(!validHost("bad host.com"));
  CHECK(!validHost(".example.com"));
  CHECK(!validHost("example.com."));
  CHECK(!validHost("exa..mple.com"));
  CHECK(!validHost("-bad.example.com"));
  CHECK(!validHost("bad-.example.com"));
  CHECK(!validHost("bad..example.com"));
  CHECK(!validHost(std::string(97, 'a').c_str()));
  CHECK(validHost(std::string(63, 'a').c_str()));
  CHECK(!validHost((std::string(64, 'a') + ".com").c_str()));

  // device id
  CHECK(validDeviceId("deskbot-a1b2c3"));
  CHECK(validDeviceId("abc"));
  CHECK(validDeviceId("a-1"));
  CHECK(validDeviceId("123456789012345678901234"));  // 24 chars
  CHECK(!validDeviceId("ab"));
  CHECK(!validDeviceId("1234567890123456789012345")); // 25 chars
  CHECK(!validDeviceId("Deskbot"));
  CHECK(!validDeviceId("-abc"));
  CHECK(!validDeviceId("abc-"));
  CHECK(!validDeviceId("a b"));
  CHECK(!validDeviceId("a/b"));
  CHECK(!validDeviceId("a#b"));
  CHECK(!validDeviceId("a+b"));
  CHECK(!validDeviceId(""));
  CHECK(!validDeviceId(nullptr));

  // user / pass
  CHECK(validUser("user1"));
  CHECK(validUser("a"));
  CHECK(!validUser(""));
  CHECK(!validUser(nullptr));
  CHECK(!validUser(std::string(65, 'u').c_str()));
  CHECK(validUser(std::string(64, 'u').c_str()));
  CHECK(!validUser("bad\nuser"));
  CHECK(validPass("s3cret-Pass!"));
  CHECK(!validPass(""));
  CHECK(!validPass(nullptr));
  CHECK(validPass(std::string(128, 'p').c_str()));
  CHECK(!validPass(std::string(129, 'p').c_str()));
  CHECK(!validPass("tab\tpass"));

  // command id
  CHECK(validCmdId("abc"));
  CHECK(validCmdId("A-B_9"));
  CHECK(validCmdId(std::string(32, 'x').c_str()));
  CHECK(!validCmdId(std::string(33, 'x').c_str()));
  CHECK(!validCmdId(""));
  CHECK(!validCmdId("a b"));
  CHECK(!validCmdId("a.b"));
  CHECK(!validCmdId("a/b"));

  // config validation
  CHECK(validateConfig(true, "broker.example.com", "user", true, "deskbot-a1b2c3") == CfgErr::Ok);
  CHECK(validateConfig(true, "broker.example.com", "user", true, "") == CfgErr::Ok);   // default id
  CHECK(validateConfig(false, "", "", false, "") == CfgErr::Ok);                       // disabled + empty
  CHECK(validateConfig(false, "bad host", "", false, "") == CfgErr::HostInvalid);
  CHECK(validateConfig(false, "", "", false, "Bad") == CfgErr::DeviceInvalid);
  CHECK(validateConfig(true, "", "user", true, "") == CfgErr::HostRequired);
  CHECK(validateConfig(true, "broker.example.com", "", true, "") == CfgErr::UserRequired);
  CHECK(validateConfig(true, "broker.example.com", "user", false, "") == CfgErr::PassRequired);
  CHECK(validateConfig(true, "broker.example.com", "bad\nuser", true, "") == CfgErr::UserInvalid);
  CHECK(std::string(cfgErrCode(CfgErr::HostInvalid)) == "host invalid");
  CHECK(std::string(cfgErrCode(CfgErr::PassRequired)) == "password required");
  CHECK(std::string(cfgErrCode(CfgErr::Ok)) == "");
  CHECK(std::string(cfgErrCode(CfgErr::DeviceInvalid)) == "device id invalid");
}

static void testTopics() {
  Topics t;
  CHECK(buildTopics("deskbot-a1b2c3", t));
  CHECK(std::string(t.cmd) == "deskbot/deskbot-a1b2c3/cmd");
  CHECK(std::string(t.state) == "deskbot/deskbot-a1b2c3/state");
  CHECK(std::string(t.resp) == "deskbot/deskbot-a1b2c3/resp");
  Topics t2;
  CHECK(!buildTopics("bad/id", t2));
  CHECK(!buildTopics("x", t2));
  // mock topics never collide between devices
  Topics a, b;
  CHECK(buildTopics("dev-one", a));
  CHECK(buildTopics("dev-two", b));
  CHECK(std::string(a.cmd) != std::string(b.cmd));
  CHECK(std::string(a.cmd) != std::string(b.resp));
  // 24-char id still fits the 64-byte topic buffers
  Topics big;
  CHECK(buildTopics("abcdefghijklmnopqrstuvwx", big));
  CHECK(strlen(big.cmd) == strlen("deskbot//cmd") + 24);
}

static void testJson() {
  JMsg m;
  const char *ok1 = "{\"id\":\"a1\",\"ts\":1800000000,\"cmd\":\"chat\",\"text\":\"salut\"}";
  CHECK(parseJson(ok1, strlen(ok1), m) == JsonErr::Ok);
  CHECK(m.n == 4);
  CHECK(findField(m, "id") && findField(m, "id")->type == JType::String);
  CHECK(std::string(findField(m, "id")->str) == "a1");
  CHECK(findField(m, "ts") && findField(m, "ts")->type == JType::Int && findField(m, "ts")->num == 1800000000LL);
  CHECK(findField(m, "cmd") && std::string(findField(m, "cmd")->str) == "chat");

  // whitespace and empty object
  const char *ws = "  { \"id\" : \"x\" , \"ts\" : 1 }  ";
  CHECK(parseJson(ws, strlen(ws), m) == JsonErr::Ok && m.n == 2);
  CHECK(parseJson("{}", 2, m) == JsonErr::Ok && m.n == 0);
  CHECK(parseJson(" { } ", 5, m) == JsonErr::Ok && m.n == 0);

  // values: bool, negative, zero, max safe int
  const char *vals = "{\"a\":true,\"b\":false,\"c\":-5,\"d\":0,\"e\":9007199254740991}";
  CHECK(parseJson(vals, strlen(vals), m) == JsonErr::Ok && m.n == 5);
  CHECK(findField(m, "a")->type == JType::Bool && findField(m, "a")->b == true);
  CHECK(findField(m, "b")->type == JType::Bool && findField(m, "b")->b == false);
  CHECK(findField(m, "c")->num == -5);
  CHECK(findField(m, "d")->num == 0);
  CHECK(findField(m, "e")->num == 9007199254740991LL);

  // string escapes
  const char *esc = "{\"text\":\"a\\\"b\\\\c\\/d\\ne\\tf\\u0041\\u00e9\\u20ac\\ud83d\\ude00\"}";
  CHECK(parseJson(esc, strlen(esc), m) == JsonErr::Ok);
  const JVal *v = findField(m, "text");
  CHECK(v && v->type == JType::String);
  if (v) {
    std::string s(v->str, v->len);
    CHECK(s == std::string("a\"b\\c/d\ne\tfA\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80"));
    CHECK(v->len == s.size());
  }

  // syntax errors -> Syntax
  const char *bad[] = {
    "", "[]", "null", "\"x\"", "{", "}", "{\"a\"}", "{\"a\":}", "{\"a\":1,}", "{\"a\":1 \"b\":2}",
    "{\"a\":01}", "{\"a\":-01}", "{\"a\":+1}", "{\"a\":1.5}", "{\"a\":1e3}", "{\"a\":1E3}",
    "{\"a\":null}", "{\"a\":[1]}", "{\"a\":{\"b\":1}}", "{\"a\":\"x}", "{\"a\":\"raw\nnewline\"}",
    "{\"a\":\"\\q\"}", "{\"a\":\"\\u00\"}", "{\"a\":\"\\u0000\"}", "{\"a\":\"\\ud83d\"}",
    "{\"a\":\"\\udc00\"}", "{\"a\":\"\\ud83d\\u0041\"}", "{\"a\":1} extra", "{\"A\":1}",
    "{\"a b\":1}", "{\"\":1}", "{\"a-b\":1}", "{\"a\":9007199254740992}", "{\"a\":-}", "{\"a\":tru}",
    "{\"a\":True}", "{'a':1}",
  };
  for (const char *s : bad) {
    JsonErr e = parseJson(s, strlen(s), m);
    if (e == JsonErr::Ok) std::fprintf(stderr, "  should fail: %s\n", s);
    CHECK(e != JsonErr::Ok);
  }

  // duplicate key rejected
  CHECK(parseJson("{\"id\":\"a\",\"id\":\"b\"}", 21, m) == JsonErr::DuplicateKey);

  // 9 fields -> TooManyKeys
  const char *many = "{\"a\":1,\"b\":1,\"c\":1,\"d\":1,\"e\":1,\"f\":1,\"g\":1,\"h\":1,\"i\":1}";
  CHECK(parseJson(many, strlen(many), m) == JsonErr::TooManyKeys);

  // key too long (16 bytes incl NUL -> max 15 chars)
  std::string longKey = "{\"" + std::string(16, 'k') + "\":1}";
  CHECK(parseJson(longKey.data(), longKey.size(), m) == JsonErr::Syntax);

  // value too long: 200 bytes ok, 201 bytes ValueTooLong
  std::string t200(200, 'a');
  std::string j200 = "{\"text\":\"" + t200 + "\"}";
  CHECK(parseJson(j200.data(), j200.size(), m) == JsonErr::Ok);
  CHECK(findField(m, "text")->len == 200);
  std::string t201(201, 'a');
  std::string j201 = "{\"text\":\"" + t201 + "\"}";
  CHECK(parseJson(j201.data(), j201.size(), m) == JsonErr::ValueTooLong);

  // raw payload > 384 bytes -> TooBig (even if valid JSON)
  std::string huge = "{\"text\":\"" + std::string(380, 'a') + "\"}";
  CHECK(parseJson(huge.data(), huge.size(), m) == JsonErr::TooBig);
  // exactly 384 bytes still parses (200-byte value + legal trailing whitespace)
  std::string fit = "{\"text\":\"" + std::string(200, 'a') + "\"" + std::string(173, ' ') + "}";
  CHECK(fit.size() == 384);
  CHECK(parseJson(fit.data(), fit.size(), m) == JsonErr::Ok);
  CHECK(findField(m, "text")->len == 200);
}

static void testCommands() {
  Command c;
  CmdErr e;

  // say with mood + whitespace
  CHECK(parseCmd(cmdJson("\"cmd\":\"say\",\"text\":\"Buna ziua\",\"mood\":\"love\""), c, &e));
  CHECK(c.kind == CmdKind::Say && std::string(c.id) == "c1" && std::string(c.text) == "Buna ziua" && std::string(c.mood) == "love");
  // say default mood -> happy
  CHECK(parseCmd(cmdJson("\"cmd\":\"say\",\"text\":\"Ora 7\""), c, &e));
  CHECK(c.kind == CmdKind::Say && std::string(c.mood) == "happy");
  // say with each valid mood
  for (int i = 0; i < kMoodCount; i++) {
    std::string j = cmdJson(std::string("\"cmd\":\"say\",\"text\":\"x\",\"mood\":\"") + kMoods[i] + "\"");
    CHECK(parseCmd(j, c, &e) && std::string(c.mood) == kMoods[i]);
  }
  // mood command
  CHECK(parseCmd(cmdJson("\"cmd\":\"mood\",\"mood\":\"cyber\""), c, &e) && c.kind == CmdKind::Mood && std::string(c.mood) == "cyber");
  // anim boundaries
  CHECK(parseCmd(cmdJson("\"cmd\":\"anim\",\"anim\":0"), c, &e) && c.kind == CmdKind::Anim && c.anim == 0);
  CHECK(parseCmd(cmdJson("\"cmd\":\"anim\",\"anim\":21"), c, &e) && c.anim == 21);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"anim\",\"anim\":22"), c, &e) && e == CmdErr::BadAnim);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"anim\",\"anim\":-1"), c, &e) && e == CmdErr::BadAnim);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"anim\",\"anim\":\"3\""), c, &e) && e == CmdErr::BadAnim);
  // chat
  CHECK(parseCmd(cmdJson("\"cmd\":\"chat\",\"text\":\"cat e vremea\""), c, &e) && c.kind == CmdKind::Chat && std::string(c.text) == "cat e vremea");
  // alarm set: explicit daily, default daily, false
  CHECK(parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":7,\"minute\":30,\"daily\":false"), c, &e));
  CHECK(c.kind == CmdKind::AlarmSet && c.hour == 7 && c.minute == 30 && c.daily == false);
  CHECK(parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":0,\"minute\":0"), c, &e) && c.hour == 0 && c.minute == 0 && c.daily == true);
  CHECK(parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":23,\"minute\":59,\"daily\":true"), c, &e) && c.hour == 23 && c.minute == 59);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":24,\"minute\":0"), c, &e) && e == CmdErr::BadHour);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":-1,\"minute\":0"), c, &e) && e == CmdErr::BadHour);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":7,\"minute\":60"), c, &e) && e == CmdErr::BadMinute);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":7,\"minute\":-1"), c, &e) && e == CmdErr::BadMinute);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":7,\"minute\":30,\"daily\":\"yes\""), c, &e) && e == CmdErr::BadDaily);
  // alarm_off
  CHECK(parseCmd(cmdJson("\"cmd\":\"alarm_off\""), c, &e) && c.kind == CmdKind::AlarmOff);

  // schema errors
  CHECK(!parseCmd(cmdJson("\"cmd\":\"say\""), c, &e) && e == CmdErr::MissingField);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"say\",\"text\":\"\""), c, &e) && e == CmdErr::BadText);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"say\",\"text\":5"), c, &e) && e == CmdErr::BadText);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"say\",\"text\":\"x\",\"mood\":\"nope\""), c, &e) && e == CmdErr::BadMood);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"mood\""), c, &e) && e == CmdErr::MissingField);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"mood\",\"mood\":\"HAPPY\""), c, &e) && e == CmdErr::BadMood);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"anim\""), c, &e) && e == CmdErr::MissingField);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm\",\"hour\":7"), c, &e) && e == CmdErr::MissingField);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"chat\""), c, &e) && e == CmdErr::MissingField);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"reboot\""), c, &e) && e == CmdErr::UnknownCmd);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"camera\""), c, &e) && e == CmdErr::UnknownCmd);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"erase_wifi\""), c, &e) && e == CmdErr::UnknownCmd);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"say\",\"text\":\"x\",\"extra\":1"), c, &e) && e == CmdErr::UnknownField);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"mood\",\"mood\":\"happy\",\"text\":\"x\""), c, &e) && e == CmdErr::UnknownField);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm_off\",\"hour\":1"), c, &e) && e == CmdErr::UnknownField);
  CHECK(!parseCmd("{\"ts\":1800000000,\"cmd\":\"alarm_off\"}", c, &e) && e == CmdErr::MissingId);
  CHECK(!parseCmd(std::string("{\"id\":\"bad id\",\"ts\":") + std::to_string(NOW) + ",\"cmd\":\"alarm_off\"}", c, &e) && e == CmdErr::BadId);
  CHECK(!parseCmd("{\"id\":\"c1\",\"cmd\":\"alarm_off\"}", c, &e) && e == CmdErr::MissingTs);
  CHECK(!parseCmd("{\"id\":\"c1\",\"ts\":\"now\",\"cmd\":\"alarm_off\"}", c, &e) && e == CmdErr::BadTs);
  CHECK(!parseCmd("{\"id\":\"c1\",\"cmd\":\"alarm_off\"}", c, &e) && e == CmdErr::MissingTs);
  CHECK(!parseCmd("{\"id\":\"c1\",\"ts\":1800000000}", c, &e) && e == CmdErr::MissingField);
  CHECK(!parseCmd("{\"id\":\"c1\",\"ts\":1800000000,\"cmd\":5}", c, &e) && e == CmdErr::UnknownCmd);

  // 60 s window: inside passes, older/newer dropped, bad clock rejected
  CHECK(parseCmd(cmdJson("\"cmd\":\"alarm_off\""), c, &e, NOW));
  CHECK(parseCmd(cmdJson("\"cmd\":\"alarm_off\""), c, &e, NOW + 60));
  CHECK(parseCmd(cmdJson("\"cmd\":\"alarm_off\""), c, &e, NOW - 60));
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm_off\""), c, &e, NOW + 61) && e == CmdErr::Expired);
  CHECK(!parseCmd(cmdJson("\"cmd\":\"alarm_off\""), c, &e, NOW - 61) && e == CmdErr::Future);
  CHECK(!parseCmd("{\"id\":\"c1\",\"ts\":100,\"cmd\":\"alarm_off\"}", c, &e, 100) && e == CmdErr::NoClock);
  CHECK(!parseCmd("{\"id\":\"c1\",\"ts\":0,\"cmd\":\"alarm_off\"}", c, &e, NOW) && e == CmdErr::Expired);

  // error reply policy: silent for parse/id/time errors, acked for schema errors
  CHECK(!cmdErrReplyable(CmdErr::BadJson));
  CHECK(!cmdErrReplyable(CmdErr::TooBig));
  CHECK(!cmdErrReplyable(CmdErr::MissingId));
  CHECK(!cmdErrReplyable(CmdErr::BadId));
  CHECK(!cmdErrReplyable(CmdErr::MissingTs));
  CHECK(!cmdErrReplyable(CmdErr::BadTs));
  CHECK(!cmdErrReplyable(CmdErr::Expired));
  CHECK(!cmdErrReplyable(CmdErr::Future));
  CHECK(!cmdErrReplyable(CmdErr::None));
  CHECK(cmdErrReplyable(CmdErr::NoClock));
  CHECK(cmdErrReplyable(CmdErr::UnknownCmd));
  CHECK(cmdErrReplyable(CmdErr::UnknownField));
  CHECK(cmdErrReplyable(CmdErr::MissingField));
  CHECK(cmdErrReplyable(CmdErr::BadText));
  CHECK(cmdErrReplyable(CmdErr::BadMood));
  CHECK(cmdErrReplyable(CmdErr::BadAnim));
  CHECK(cmdErrReplyable(CmdErr::BadHour));
  CHECK(cmdErrReplyable(CmdErr::BadMinute));
  CHECK(cmdErrReplyable(CmdErr::BadDaily));
  CHECK(std::string(cmdErrCode(CmdErr::NoClock)) == "clock");
  CHECK(std::string(cmdErrCode(CmdErr::UnknownCmd)) == "unknown cmd");
  CHECK(std::string(cmdErrCode(CmdErr::BadMood)) == "bad mood");
  CHECK(std::string(cmdErrCode(CmdErr::UnknownField)) == "unknown field");
  CHECK(std::string(cmdErrCode(CmdErr::BadJson)) == "bad command");
}

static void testDedupe() {
  Dedupe d;
  d.clear();
  CHECK(!d.seen("a"));
  d.remember("a");
  CHECK(d.seen("a"));
  CHECK(!d.seen("b"));
  for (int i = 0; i < 16; i++) d.remember(("id" + std::to_string(i)).c_str());
  // 16 newer ids pushed "a" out of the ring
  CHECK(d.seen("id0"));
  CHECK(d.seen("id15"));
  CHECK(!d.seen("a"));
  d.remember("id0");
  CHECK(d.seen("id0"));
  CHECK(d.seen("id1"));
  d.clear();
  CHECK(!d.seen("id0"));
  d.remember("");
  CHECK(!d.seen(""));
  CHECK(!d.seen(nullptr));
}

static void testRateLimiter() {
  RateLimiter r;
  r.reset();
  for (int i = 0; i < 5; i++) CHECK(r.allow(1000));
  CHECK(!r.allow(1000));
  CHECK(!r.allow(2999));
  CHECK(r.allow(3000));          // one token after 2 s
  CHECK(!r.allow(3000));
  CHECK(!r.allow(4999));
  CHECK(r.allow(5000));          // 2 s after the last refill timestamp
  CHECK(!r.allow(5000));         // only one token was refilled
  CHECK(r.allow(30000));         // long idle -> full bucket
  CHECK(r.tokens() == 4);
  for (int i = 0; i < 4; i++) CHECK(r.allow(30000));
  CHECK(!r.allow(30000));
  // burst refill: after 20 s the bucket is full again (5 tokens max, not 15)
  CHECK(r.allow(50100));
  CHECK(r.tokens() == 4);
  // wrap-safe near uint32 max
  RateLimiter w;
  w.reset();
  for (int i = 0; i < 5; i++) CHECK(w.allow(0xFFFFFF00u));
  CHECK(!w.allow(0xFFFFFFFFu));
  CHECK(!w.allow(0x00000010u));  // wrapped, but only 0x110 ms elapsed
  CHECK(w.allow(0x000006D0u));   // wrapped past 0: exactly 2000 ms since last refill
  CHECK(!w.allow(0x000006D0u));
}

static void testLocalChatKind() {
  // read-only: time
  CHECK(localChatKind("cat e ceasul") == LocalKind::Time);
  CHECK(localChatKind("Cât e ceasul?") == LocalKind::Time);
  CHECK(localChatKind("ce ora e") == LocalKind::Time);
  CHECK(localChatKind("Ce oră este acum?") == LocalKind::Time);
  CHECK(localChatKind("cat este ora") == LocalKind::Time);
  CHECK(localChatKind("cât e ora?") == LocalKind::Time);
  CHECK(localChatKind("Cât este ceasul acum?") == LocalKind::Time);
  CHECK(localChatKind("ora") == LocalKind::Time);
  CHECK(localChatKind("ceas") == LocalKind::Time);
  CHECK(localChatKind("ora.") == LocalKind::Time);

  // local actions / hardware / state changes MUST NOT be answered locally
  const char *danger[] = {
    "sterge wifi", "șterge wi-fi", "sterge reteaua", "reseteaza wifi", "schimba parola wifi",
    "ce vezi", "ce vezi acum", "fa o poza", "poza", "camera", "porneste camera", "deschide camera",
    "restart", "restart robot", "reporneste", "repornește", "reload", "reboot",
    "pauza", "pauzeaza", "continua", "mod noapte", "noapte buna", "somn usor",
    "trezeste pc", "porneste pc", "wake pc", "wake on lan", "wol",
    "setari", "deschide setarile", "arata ip", "care e ipul", "ip", "ce retea am",
    "pune alarma la 7:30", "opreste alarma", "anuleaza alarma", "la cat e alarma",
    "opreste", "stop", "inchide", "da", "nu", "sigur", "ok", "confirma",
    "cate grade ai", "temperatura", "volum", "suna", "canta", "ce faci",
    "", "   ", "?",
  };
  for (const char *s : danger) {
    LocalKind k = localChatKind(s);
    if (k != LocalKind::None) std::fprintf(stderr, "  must not be local: '%s'\n", s);
    CHECK(k == LocalKind::None);
  }
  // word-boundary guard: "ce oras"/"cat e orasul" are not clock questions
  CHECK(localChatKind("ce oras") == LocalKind::None);
  CHECK(localChatKind("ce oras imi place") == LocalKind::None);
  CHECK(localChatKind("cat e orasul") == LocalKind::None);
  CHECK(localChatKind("cât e orașul") == LocalKind::None);
  // clock questions with extra words still work as Time (only when exact clock phrase present)
  CHECK(localChatKind("spune-mi ce ora e") == LocalKind::Time);
  CHECK(localChatKind("cat este ora acum") == LocalKind::Time);
  // not triggered by words embedded in other text
  CHECK(localChatKind("orar") == LocalKind::None);
  CHECK(localChatKind("ceasornic") == LocalKind::None);
}

static void testWriters() {
  char buf[768];
  size_t n = formatReply(buf, sizeof(buf), "c1", true, nullptr, "Salut!", "happy");
  CHECK(n == strlen(buf));
  CHECK(std::string(buf) == "{\"id\":\"c1\",\"ok\":true,\"text\":\"Salut!\",\"mood\":\"happy\"}");

  n = formatReply(buf, sizeof(buf), "c2", false, "busy", nullptr, nullptr);
  CHECK(std::string(buf) == "{\"id\":\"c2\",\"ok\":false,\"error\":\"busy\"}");

  n = formatReply(buf, sizeof(buf), "c3", false, "ai", "Nu pot", "neutral");
  CHECK(std::string(buf) == "{\"id\":\"c3\",\"ok\":false,\"text\":\"Nu pot\",\"mood\":\"neutral\",\"error\":\"ai\"}");

  // escaping in replies and state
  formatReply(buf, sizeof(buf), "c4", true, nullptr, "linia1\n\"citat\" \\ fim", nullptr);
  CHECK(std::string(buf) == "{\"id\":\"c4\",\"ok\":true,\"text\":\"linia1\\n\\\"citat\\\" \\\\ fim\"}");

  formatReply(buf, sizeof(buf), "c5", true, nullptr, "ctrl\x01\x1f", nullptr);
  CHECK(std::string(buf) == "{\"id\":\"c5\",\"ok\":true,\"text\":\"ctrl\\u0001\\u001f\"}");

  // text truncation to 240 bytes, never cutting a UTF-8 character
  std::string ascii(300, 'a');
  formatReply(buf, sizeof(buf), "c6", true, nullptr, ascii.c_str(), nullptr);
  CHECK(std::string(buf) == "{\"id\":\"c6\",\"ok\":true,\"text\":\"" + std::string(240, 'a') + "\"}");

  std::string mixed = std::string(238, 'a') + "\xe2\x82\xac" + "ZZ";  // 238 + 3 = 241 > 240
  formatReply(buf, sizeof(buf), "c7", true, nullptr, mixed.c_str(), nullptr);
  CHECK(std::string(buf) == "{\"id\":\"c7\",\"ok\":true,\"text\":\"" + std::string(238, 'a') + "\"}");

  std::string exact = std::string(237, 'a') + "\xe2\x82\xac";  // exactly 240 bytes
  formatReply(buf, sizeof(buf), "c8", true, nullptr, exact.c_str(), nullptr);
  CHECK(std::string(buf) == "{\"id\":\"c8\",\"ok\":true,\"text\":\"" + exact + "\"}");

  // worst case fits the 768-byte reply buffer used by remote.cpp
  std::string escWorst(240, '"');
  n = formatReply(buf, sizeof(buf), std::string(32, 'i').c_str(), true, "bad text", escWorst.c_str(), "surprised");
  CHECK(n > 0 && n < sizeof(buf));
  CHECK(buf[0] == '{' && buf[n - 1] == '}');
  CHECK(n == strlen(buf));

  // small / null buffers never overflow or crash
  char tiny[8];
  n = formatReply(tiny, sizeof(tiny), "c9", true, nullptr, "text lung", nullptr);
  CHECK(n == sizeof(tiny) - 1 && tiny[7] == '\0');
  formatReply(nullptr, 0, "c9", true, nullptr, "x", nullptr);
  formatState(nullptr, 0, true, nullptr);

  // state payloads
  n = formatState(buf, sizeof(buf), true, nullptr);
  CHECK(n == strlen(buf) && std::string(buf) == "{\"online\":true}");
  n = formatState(buf, sizeof(buf), false, "ai_ram");
  CHECK(std::string(buf) == "{\"online\":false,\"reason\":\"ai_ram\"}");
  n = formatState(buf, sizeof(buf), false, "low_ram");
  CHECK(std::string(buf) == "{\"online\":false,\"reason\":\"low_ram\"}");
  n = formatState(buf, sizeof(buf), false, "lost");
  CHECK(std::string(buf) == "{\"online\":false,\"reason\":\"lost\"}");
  n = formatState(buf, sizeof(buf), false, nullptr);
  CHECK(std::string(buf) == "{\"online\":false}");
  // state reasons are short and never need escaping
  formatState(buf, sizeof(buf), false, "a\"b");
  CHECK(std::string(buf) == "{\"online\":false,\"reason\":\"a\\\"b\"}");

  // reply ids are always safe ids from parseCommand, but pending replies pass
  // the parsed id straight through; verify a normal id round-trips unchanged
  formatReply(buf, sizeof(buf), "A-B_9", false, "busy", nullptr, nullptr);
  CHECK(std::string(buf) == "{\"id\":\"A-B_9\",\"ok\":false,\"error\":\"busy\"}");
}

int main() {
  testValidation();
  testTopics();
  testJson();
  testCommands();
  testDedupe();
  testRateLimiter();
  testLocalChatKind();
  testWriters();
  if (g_fail) {
    std::fprintf(stderr, "test_remote: %d of %d checks FAILED\n", g_fail, g_checks);
    return 1;
  }
  std::printf("test_remote: %d checks passed\n", g_checks);
  return 0;
}
