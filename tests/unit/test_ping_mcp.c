// The unit test of the MCP protocol of PING (apps_gos/ping/ping_mcp.c): the clients of the revision 2026-07-28 (their
// headers, server/discover) and the older ones (initialize), the tools with good and with wrong arguments, the errors,
// the texts out (JSON) and the letters of the board.
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include <string.h>
#include "../../apps_gos/ping/ping_mcp.h"
#include "tfnet/tfnet.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

#define META                                                                                                           \
    "\"_meta\":{\"io.modelcontextprotocol/protocolVersion\":\"2026-07-28\",\"io.modelcontextprotocol/"                 \
    "clientInfo\":{\"name\":\"opencode\",\"version\":\"2\"},\"io.modelcontextprotocol/clientCapabilities\":{}}"

static mcp_call_t C;
static char O[4096];
static int ST;

static mcp_do_t old(const char *body)
{
    const mcp_in_t in = {"POST", body, (int)strlen(body), "claude-code/2.1.356 (cli)", "2025-11-25", "", ""};
    return mcp_read(&in, &C, &ST, O, sizeof O);
}
static mcp_do_t new (const char *body, const char *method, const char *name)
{
    const mcp_in_t in = {"POST", body, (int)strlen(body), "x", "2026-07-28", method, name};
    return mcp_read(&in, &C, &ST, O, sizeof O);
}
static bool has(const char *s)
{
    return strstr(O, s) != NULL;
}
static bool json(void)  // the answer is one JSON object with a result or an error, and it is whole
{
    const tn_js_t r = tn_js_root(O, (int)strlen(O));
    return r.p && O[strlen(O) - 1] == '}' && (tn_js_ok(tn_js_key(r, "result")) || tn_js_ok(tn_js_key(r, "error")));
}

static void lifecycle(void)
{
    // the older clients
    const mcp_in_t first = {"POST", NULL, 0, "claude-code/2.1.356 (cli)", "", "", ""};
    mcp_in_t in = first;
    in.body =
            "{\"jsonrpc\":\"2.0\",\"id\":0,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\"}}";
    in.len = (int)strlen(in.body);
    CHECK(mcp_read(&in, &C, &ST, O, sizeof O) == MCP_ANSWER && ST == 200 && json());
    CHECK(has("\"id\":0,") && has("\"protocolVersion\":\"2025-06-18\"") && !has("resultType"));
    old("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2031-01-01\"}}");
    CHECK(ST == 200 && has("\"protocolVersion\":\"2025-11-25\""));
    old("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}");
    CHECK(ST == 202 && !O[0]);
    // a request that its client takes back: only with an id that is a text
    CHECK(old("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/"
              "cancelled\",\"params\":{\"requestId\":\"a-1\",\"reason\":"
              "\"Answered in the chat\"}}") == MCP_CANCEL);
    CHECK(ST == 202 && !O[0] && !strcmp(C.id, "\"a-1\"") && !strcmp(C.text, "Answered in the chat"));
    CHECK(old("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/cancelled\",\"params\":{\"requestId\":\"a-1\"}}") ==
          MCP_CANCEL);
    CHECK(ST == 202 && !C.text[0]);
    CHECK(old("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/cancelled\",\"params\":{\"requestId\":7}}") ==
          MCP_ANSWER);
    CHECK(ST == 202 && !O[0]);
    CHECK(old("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/cancelled\"}") == MCP_ANSWER && ST == 202);
    old("{\"jsonrpc\":\"2.0\",\"id\":\"a-1\",\"method\":\"ping\"}");
    CHECK(ST == 200 && !strcmp(O, "{\"jsonrpc\":\"2.0\",\"id\":\"a-1\",\"result\":{}}"));
    old("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}");
    CHECK(ST == 200 && json() && has("\"name\":\"ask\"") && !has("ttlMs") && strlen(O) < sizeof O - 200);
    old("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"server/discover\",\"params\":{}}");
    CHECK(ST == 200 && has("-32601"));
    // the new ones
    new ("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"server/discover\",\"params\":{" META "}}", "server/discover", "");
    CHECK(ST == 200 && json() && has("\"supportedVersions\":[\"2026-07-28\"]") && has("\"resultType\":\"complete\""));
    CHECK(!strcmp(C.who, "OpenCode"));
    new ("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/list\",\"params\":{" META "}}", "tools/list", "");
    CHECK(ST == 200 && json() && has("\"ttlMs\"") && strlen(O) < sizeof O - 100);
    new ("{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"ping\",\"params\":{" META "}}", "ping", "");
    CHECK(ST == 404 && has("-32601"));
    new ("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/list\",\"params\":{" META "}}", "tools/call", "");
    CHECK(ST == 400 && has("-32020"));
    new ("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/list\",\"params\":{}}", "tools/list", "");
    CHECK(ST == 400 && has("-32602"));
    in = first;
    in.version = "2027-01-01";
    in.method = "tools/list";
    in.body = "{\"id\":8,\"method\":\"tools/list\",\"params\":{\"_meta\":{\"io.modelcontextprotocol/"
              "protocolVersion\":\"2027-01-01\"}}}";
    in.len = (int)strlen(in.body);
    mcp_read(&in, &C, &ST, O, sizeof O);
    CHECK(ST == 400 && json() && has("-32022") && has("\"requested\":\"2027-01-01\""));
    // no JSON-RPC
    in.verb = "GET";
    mcp_read(&in, &C, &ST, O, sizeof O);
    CHECK(ST == 405 && !O[0]);
    old("[1,2]");
    CHECK(ST == 400 && has("-32700") && has("\"id\":null"));
    old("");
    CHECK(ST == 400 && has("-32700"));
    old("{\"id\":{\"a\":1},\"method\":\"ping\"}");
    CHECK(ST == 400 && has("-32600"));
}

#define CALL(tool, args)                                                                                               \
    "{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"tools/call\",\"params\":{\"name\":\"" tool "\",\"arguments\":" args "}}"

static void tools(void)
{
    CHECK(old(CALL("notify", "{\"text\":\"The build is \\\"green\\\"\\nPerch\\u00e9 no?\"}")) == MCP_NOTIFY);
    CHECK(!strcmp(C.text, "The build is \"green\"\nPerch\xc3\xa9 no?") && !C.urgent && !strcmp(C.who, "Claude Code"));
    mcp_result(&C, "a \"b\"\nc", false, O, sizeof O);
    CHECK(json() && has("\"text\":\"a \\\"b\\\"\\nc\"") && has("\"isError\":false") && has("\"id\":9"));
    CHECK(old(CALL("ask", "{\"question\":\"Deploy?\",\"urgent\":true}")) == MCP_ASK);
    CHECK(C.n == 2 && !strcmp(C.opt[1], "NO") && C.secs == 120 && C.urgent);
    CHECK(old(CALL("ask", "{\"question\":\"Q\",\"options\":[\"a\",\"b \\u2192 c\",\"d\"],\"timeout_s\":5}")) ==
          MCP_ASK);
    CHECK(C.n == 3 && !strcmp(C.opt[1], "b \xe2\x86\x92 c") && C.secs == 10);
    CHECK(old(CALL("ask", "{\"question\":\"Q\",\"timeout_s\":99999}")) == MCP_ASK && C.secs == 3600);
    // the wrong ones: a result that the agent can read
    static const char *const BAD[] = {
            CALL("notify", "{}"),
            CALL("notify", "{\"text\":\"  \"}"),
            CALL("notify", "{\"text\":7}"),
            CALL("ask", "{\"question\":\"Q\",\"options\":[\"a\"]}"),
            CALL("ask", "{\"question\":\"Q\",\"options\":\"ab\"}"),
            CALL("ask", "{\"question\":\"Q\",\"options\":[\"a\",\"\"]}"),
            CALL("ask", "{\"question\":\"Q\",\"options\":[\"a\",3]}"),
            CALL("ask", "{\"question\":\"Q\",\"options\":[\"1\",\"2\",\"3\",\"4\",\"5\",\"6\",\"7\"]}"),
            CALL("ask", "{\"question\":\"Q\",\"options\":[\"a\",\"an option that is much too long\"]}"),
    };
    for (size_t i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
        CHECK(old(BAD[i]) == MCP_ANSWER && ST == 200 && json() && has("\"isError\":true"));
    }
    char b[1024], t[600] = "";
    for (int i = 0; i < 201; i++) {
        strcat(t, "x");
    }
    snprintf(b, sizeof b, CALL("notify", "{\"text\":\"%s\"}"), t);
    CHECK(old(b) == MCP_ANSWER && has("too long"));
    snprintf(b, sizeof b, CALL("notify", "{\"text\":\"%s\"}"), t + 1);
    CHECK(old(b) == MCP_NOTIFY && strlen(C.text) == 200);
    CHECK(old(CALL("dance", "{}")) == MCP_ANSWER && has("-32602"));
    // the new clients: the name of the tool is in a header too
    const char *n =
            "{\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"notify\",\"arguments\":{\"text\":\"t\"}," META
            "}}";
    CHECK(new (n, "tools/call", "notify") == MCP_NOTIFY && !strcmp(C.who, "OpenCode"));
    CHECK(new (n, "tools/call", "ask") == MCP_ANSWER &&ST == 400 && has("-32020"));
    mcp_result(&C, "x", true, O, sizeof O);
    CHECK(json() && has("\"resultType\":\"complete\"") && has("\"isError\":true"));
}

static void fold(void)
{
    char o[64];
    ping_fold("Perch\xc3\xa9 \xc3\xa8 cos\xc3\xac \xe2\x80\x94 \xc5\x81\xc3\xb3"
              "d\xc5\xba",
              o, sizeof o);
    CHECK(!strcmp(o, "Perche e cosi \xe2\x80\x94 Lodz"));
    ping_fold("ok \xf0\x9f\x9a\x80 5\xe2\x82\xac \xe2\x86\x92 \xd7\xa9\xd7\x9c \xd0\x96", o, sizeof o);
    CHECK(!strcmp(o, "ok  5EUR -> \xd7\xa9\xd7\x9c ?"));
    ping_fold("cut \xc3", o, sizeof o);
    CHECK(!strcmp(o, "cut ?"));
    ping_fold("0123456789012345", o, 12);
    CHECK(strlen(o) < 12);
}

int main(void)
{
    lifecycle();
    tools();
    fold();
    printf(s_fail ? "%d checks FAILED\n" : "test_ping_mcp OK\n", s_fail);
    return s_fail != 0;
}
