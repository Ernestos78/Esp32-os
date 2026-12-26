// Host tests for weather_net.cpp: offline, transport/API errors, 15-minute
// cache and city changes. The ESP HTTP client and cJSON are replaced by small
// host fakes; the weather_net.cpp code under test is the real firmware file.
#include "weather_net.h"
#include "weather.h"
#include "net.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "cJSON.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* ---- minimal JSON tree used by the firmware's cJSON calls ---- */
enum { CJ_NULL, CJ_BOOL, CJ_NUMBER, CJ_STRING, CJ_ARRAY, CJ_OBJECT };

struct Parser { const char *s; size_t i; };

static void skip_ws(Parser &p) {
  while (p.s[p.i] == ' ' || p.s[p.i] == '\t' || p.s[p.i] == '\n' || p.s[p.i] == '\r') p.i++;
}

static std::string parse_str(Parser &p) {
  std::string out;
  if (p.s[p.i] != '"') return out;
  p.i++;
  while (p.s[p.i] && p.s[p.i] != '"') {
    char c = p.s[p.i++];
    if (c == '\\' && p.s[p.i]) {
      char e = p.s[p.i++];
      switch (e) {
        case 'n': out.push_back('\n'); break;
        case 't': out.push_back('\t'); break;
        case 'r': out.push_back('\r'); break;
        case 'b': out.push_back('\b'); break;
        case 'f': out.push_back('\f'); break;
        case 'u': p.i += 4; out.push_back('?'); break;
        default: out.push_back(e); break;
      }
    } else {
      out.push_back(c);
    }
  }
  if (p.s[p.i] == '"') p.i++;
  return out;
}

static cJSON *make_node(int type) {
  cJSON *n = (cJSON *)calloc(1, sizeof(cJSON));
  if (n) n->type = type;
  return n;
}

static cJSON *parse_value(Parser &p);

static cJSON *parse_object(Parser &p) {
  cJSON *obj = make_node(CJ_OBJECT);
  if (!obj) return nullptr;
  p.i++;   // {
  skip_ws(p);
  if (p.s[p.i] == '}') { p.i++; return obj; }
  cJSON **tail = &obj->child;
  for (;;) {
    skip_ws(p);
    if (p.s[p.i] != '"') { cJSON_Delete(obj); return nullptr; }
    std::string key = parse_str(p);
    skip_ws(p);
    if (p.s[p.i] != ':') { cJSON_Delete(obj); return nullptr; }
    p.i++;
    cJSON *val = parse_value(p);
    if (!val) { cJSON_Delete(obj); return nullptr; }
    val->string = strdup(key.c_str());
    *tail = val;
    tail = &val->next;
    skip_ws(p);
    if (p.s[p.i] == ',') { p.i++; continue; }
    if (p.s[p.i] == '}') { p.i++; break; }
    cJSON_Delete(obj);
    return nullptr;
  }
  return obj;
}

static cJSON *parse_array(Parser &p) {
  cJSON *arr = make_node(CJ_ARRAY);
  if (!arr) return nullptr;
  p.i++;   // [
  skip_ws(p);
  if (p.s[p.i] == ']') { p.i++; return arr; }
  cJSON **tail = &arr->child;
  for (;;) {
    cJSON *val = parse_value(p);
    if (!val) { cJSON_Delete(arr); return nullptr; }
    *tail = val;
    tail = &val->next;
    skip_ws(p);
    if (p.s[p.i] == ',') { p.i++; continue; }
    if (p.s[p.i] == ']') { p.i++; break; }
    cJSON_Delete(arr);
    return nullptr;
  }
  return arr;
}

static cJSON *parse_value(Parser &p) {
  skip_ws(p);
  char c = p.s[p.i];
  if (c == '{') return parse_object(p);
  if (c == '[') return parse_array(p);
  if (c == '"') {
    cJSON *n = make_node(CJ_STRING);
    if (!n) return nullptr;
    std::string v = parse_str(p);
    n->valuestring = strdup(v.c_str());
    return n;
  }
  if (strncmp(p.s + p.i, "true", 4) == 0) { p.i += 4; cJSON *n = make_node(CJ_BOOL); n->valueint = 1; return n; }
  if (strncmp(p.s + p.i, "false", 5) == 0) { p.i += 5; return make_node(CJ_BOOL); }
  if (strncmp(p.s + p.i, "null", 4) == 0) { p.i += 4; return make_node(CJ_NULL); }
  if (c == '-' || (c >= '0' && c <= '9')) {
    char *end = nullptr;
    double v = strtod(p.s + p.i, &end);
    if (!end || end == p.s + p.i) return nullptr;
    p.i = (size_t)(end - p.s);
    cJSON *n = make_node(CJ_NUMBER);
    if (!n) return nullptr;
    n->valuedouble = v;
    n->valueint = (int)v;
    return n;
  }
  return nullptr;
}

cJSON *cJSON_Parse(const char *text) {
  if (!text) return nullptr;
  Parser p{text, 0};
  cJSON *v = parse_value(p);
  if (!v) return nullptr;
  skip_ws(p);
  if (p.s[p.i] != '\0') { cJSON_Delete(v); return nullptr; }
  return v;
}

void cJSON_Delete(cJSON *item) {
  while (item) {
    cJSON *next = item->next;
    if (item->child) cJSON_Delete(item->child);
    free(item->string);
    free(item->valuestring);
    free(item);
    item = next;
  }
}

cJSON *cJSON_GetObjectItem(const cJSON *object, const char *name) {
  if (!object || !name) return nullptr;
  for (cJSON *c = object->child; c; c = c->next)
    if (c->string && strcmp(c->string, name) == 0) return c;
  return nullptr;
}

cJSON *cJSON_GetArrayItem(const cJSON *array, int idx) {
  if (!array || idx < 0) return nullptr;
  cJSON *c = array->child;
  for (int i = 0; c && i < idx; i++) c = c->next;
  return c;
}

int cJSON_IsNumber(const cJSON *item) { return item && item->type == CJ_NUMBER; }

/* ---- fake network / clock / HTTP transport ---- */
struct FakeResponse { bool transport_ok; int status; std::string body; };

static std::vector<FakeResponse> g_queue;
static int g_calls = 0;
static bool g_net = false;
static int64_t g_now_ms = 0;

extern "C" bool net_connected(void) { return g_net; }
extern "C" int64_t esp_timer_get_time(void) { return g_now_ms * 1000; }
extern "C" const char *esp_err_to_name(esp_err_t) { return "ERR"; }

esp_err_t esp_crt_bundle_attach(void *) { return ESP_OK; }

struct FakeClient {
  std::string url;
  http_event_handle_cb handler;
  void *user;
  int status;
};

esp_http_client_handle_t esp_http_client_init(const esp_http_client_config_t *cfg) {
  FakeClient *c = new FakeClient;
  c->url = (cfg && cfg->url) ? cfg->url : "";
  c->handler = cfg ? cfg->event_handler : nullptr;
  c->user = cfg ? cfg->user_data : nullptr;
  c->status = 0;
  return (esp_http_client_handle_t)c;
}

esp_err_t esp_http_client_set_header(esp_http_client_handle_t, const char *, const char *) { return ESP_OK; }

esp_err_t esp_http_client_perform(esp_http_client_handle_t h) {
  FakeClient *c = (FakeClient *)h;
  g_calls++;
  if (g_queue.empty()) return ESP_FAIL;
  FakeResponse r = g_queue.front();
  g_queue.erase(g_queue.begin());
  c->status = r.status;
  if (!r.transport_ok) return ESP_FAIL;
  if (c->handler && !r.body.empty()) {
    esp_http_client_event_t ev{};
    ev.event_id = HTTP_EVENT_ON_DATA;
    ev.client = h;
    ev.data = (void *)r.body.data();
    ev.data_len = (int)r.body.size();
    ev.user_data = c->user;
    if (c->handler(&ev) != ESP_OK) return ESP_FAIL;
  }
  return ESP_OK;
}

int esp_http_client_get_status_code(esp_http_client_handle_t h) { return ((FakeClient *)h)->status; }
esp_err_t esp_http_client_cleanup(esp_http_client_handle_t h) { delete (FakeClient *)h; return ESP_OK; }

static void push_ok(int status, const char *body) { g_queue.push_back({true, status, body ? body : ""}); }
static void push_fail(void) { g_queue.push_back({false, 0, ""}); }

static const char *GEO_CHISINAU = "{\"results\":[{\"name\":\"Chisinau\",\"latitude\":47.00556,\"longitude\":28.8575}]}";
static const char *GEO_NEW_YORK = "{\"results\":[{\"name\":\"New York\",\"latitude\":40.7128,\"longitude\":-74.0060}]}";
static const char *GEO_BERLIN = "{\"results\":[{\"name\":\"Berlin\",\"latitude\":52.52,\"longitude\":13.405}]}";
static const char *WX_CHISINAU = "{\"current\":{\"temperature_2m\":3.2,\"apparent_temperature\":0.5,\"weather_code\":61,\"wind_speed_10m\":12.4}}";

static void test_offline() {
  g_net = false;
  g_now_ms = 1000;
  int before = g_calls;
  std::string text, mood;
  weather_answer("Chisinau", false, text, mood);
  CHECK(text == "Nu am internet pentru vreme.");
  CHECK(mood == "sad");
  CHECK(g_calls == before);       // no HTTP attempt while offline
  CHECK(g_queue.empty());
}

static void test_errors_when_connected() {
  g_net = true;
  g_now_ms = 2000;
  std::string text, mood;

  /* Geocoding transport failure on a live link is not "no internet". */
  int before = g_calls;
  push_fail();
  weather_answer("Chisinau", false, text, mood);
  CHECK(text == "Vremea nu raspunde acum.");
  CHECK(mood == "sad");
  CHECK(g_calls == before + 1);
  CHECK(g_queue.empty());

  /* Empty result list = city not found. */
  before = g_calls;
  push_ok(200, "{\"results\":[]}");
  weather_answer("Chisinau", false, text, mood);
  CHECK(text == "Nu am gasit orasul Chisinau.");
  CHECK(mood == "think");
  CHECK(g_calls == before + 1);

  /* Geocode works, forecast transport fails: API error, not offline. */
  before = g_calls;
  push_ok(200, GEO_CHISINAU);
  push_fail();
  weather_answer("Chisinau", false, text, mood);
  CHECK(text == "Vremea nu raspunde acum.");
  CHECK(mood == "sad");
  CHECK(g_calls == before + 2);
}

static void test_cache() {
  g_net = true;
  g_now_ms = 5000;
  std::string text, mood;

  int before = g_calls;
  push_ok(200, WX_CHISINAU);
  weather_answer("Chisinau", false, text, mood);
  CHECK(text == "Chisinau: 3.2 C, ploaie slaba, vant 12 km/h.");
  CHECK(mood == "neutral");
  CHECK(g_calls == before + 1);   // coordinates were cached by the previous test

  /* Cache hit serves both formats without network. */
  before = g_calls;
  weather_answer("Chisinau", true, text, mood);
  CHECK(text == "Chisinau: 3.2 C, resimtire 0.5 C.");
  CHECK(g_calls == before);

  /* A fresh cache is still used when the link drops within 15 minutes. */
  g_net = false;
  g_now_ms = 5000 + 14 * 60 * 1000;
  before = g_calls;
  weather_answer("Chisinau", false, text, mood);
  CHECK(text == "Chisinau: 3.2 C, ploaie slaba, vant 12 km/h.");
  CHECK(g_calls == before);

  /* After 15 minutes the cache expires and offline shows the clear message. */
  g_now_ms = 5000 + 15 * 60 * 1000;
  weather_answer("Chisinau", false, text, mood);
  CHECK(text == "Nu am internet pentru vreme.");
  CHECK(g_calls == before);

  /* Back online with a different city: geocode + forecast are fetched again. */
  g_net = true;
  g_now_ms += 1000;
  before = g_calls;
  push_ok(200, GEO_NEW_YORK);
  push_ok(200, "{\"current\":{\"temperature_2m\":10.0,\"apparent_temperature\":9.0,\"weather_code\":0,\"wind_speed_10m\":5.0}}");
  weather_answer("New York", false, text, mood);
  CHECK(text == "New York: 10.0 C, senin, vant 5 km/h.");
  CHECK(g_calls == before + 2);
  CHECK(g_queue.empty());
}

static void test_bad_responses_and_city() {
  g_net = true;
  g_now_ms = 20000;
  std::string text, mood;

  /* HTTP 500 from geocoding. */
  int before = g_calls;
  push_ok(500, "");
  weather_answer("Paris", false, text, mood);
  CHECK(text == "Vremea nu raspunde acum.");
  CHECK(g_calls == before + 1);

  /* Invalid JSON from the forecast endpoint. */
  before = g_calls;
  push_ok(200, GEO_BERLIN);
  push_ok(200, "not json");
  weather_answer("Berlin", false, text, mood);
  CHECK(text == "Vremea nu raspunde acum.");
  CHECK(g_calls == before + 2);

  /* Blank city falls back to Chisinau; empty/null input is NUL-safe. */
  before = g_calls;
  push_ok(200, GEO_CHISINAU);
  push_ok(200, "{\"current\":{\"temperature_2m\":-1.5,\"apparent_temperature\":-4.0,\"weather_code\":3,\"wind_speed_10m\":7.0}}");
  weather_answer("   ", false, text, mood);
  CHECK(text == "Chisinau: -1.5 C, innorat, vant 7 km/h.");
  CHECK(g_calls == before + 2);
  before = g_calls;
  weather_answer(nullptr, false, text, mood);
  CHECK(text == "Chisinau: -1.5 C, innorat, vant 7 km/h.");
  CHECK(g_calls == before);
}

int main() {
  test_offline();
  test_errors_when_connected();
  test_cache();
  test_bad_responses_and_city();
  printf(fails ? "test_weather_net: %d FAILURES\n" : "test_weather_net: ALL OK\n", fails);
  return fails ? 1 : 0;
}
