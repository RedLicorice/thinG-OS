#pragma once

// THE WEB REQUESTS OF AN APP (the permission class "web.serve", ANSWERS REQUESTS FROM YOUR NETWORK): a computer in the
// network calls the board at http://<board>/x/<id of the app>, and the WATCHER of the app (watch.h) answers, also while
// another app runs and with the screen off. An MCP server for the agents of a computer is the first use (PING).
//
// The rules:
// - tfn_web_serve() is for init() of the watcher. The requests come to fn on the watch task, one at a time (the rules
//   of a service tick: no screen, no sound, no touch, WATCH_SVC_BUDGET_MS). It counts as a background service: SETUP >
//   NOTIFICATIONS shows it, the user can stop it there, and it takes one of the WATCH_SVC_MAX places.
// - THE KEY: the board makes a key for each app and checks it before fn sees a request ("Authorization: Bearer <key>",
//   else 401). A web page of another site gets 403. The app shows the key (tfn_web_key), or the user takes it from the
//   page of the board (APPS > CONNECT AGENTS) after a tap on the board. The web password of the board is not asked here.
// - A body of TFN_WEB_BODY bytes at most, TFN_WEB_MAX requests at a time (else 413 and 503).
// - The answer comes in fn (tfn_web_answer), or later: tfn_web_hold() keeps the request open, for example until the user
//   gives an answer in the app. The board then sends the answer as an event stream (text/event-stream, one message) and
//   a comment line each 10 s, so that no proxy closes it and the board knows when the client goes away.
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define TFN_WEB_BODY 4096
#define TFN_WEB_MAX  4

// the events of a request
enum {
    TFN_WEB_REQUEST,  // a new request: answer it or hold it now (no answer and no hold: the client gets 500)
    TFN_WEB_WAKE,     // (a held request) the app called tfn_web_wake() for it
    TFN_WEB_TIME,     // (held) its time is over: the last chance for an answer
    TFN_WEB_GONE      // (held) the client went away, or the user stopped the service: no answer is possible
};
// a request; the texts live only during the call ("" = the client did not send it)
typedef struct {
    uint32_t id;       // the request, for tfn_web_answer(), tfn_web_hold(), tfn_web_wake()
    int event;         // TFN_WEB_*
    const char *verb;  // "GET", "POST", ...
    const char *path;  // what comes after /x/<id>, with its query
    const char *body;  // (a 0 follows its len bytes)
    int len;
    const char *agent;    // the header User-Agent
    const char *version;  // MCP-Protocol-Version
    const char *method;   // Mcp-Method
    const char *name;     // Mcp-Name
} tfn_web_req_t;

// (init() of the watcher) kind = what the address is for, 11 characters at most: "mcp" = an MCP server (the page of the
// board and the companion app then show how to connect an agent). false: no place, or off after a fault.
bool tfn_web_serve(const char *kind, void (*fn)(const tfn_web_req_t *req));
// (in fn) the answer: an HTTP status, the content type and the text (the board copies them). In a held request the
// status and the type do not count: the text goes out as one message of the stream. body NULL = no body.
bool tfn_web_answer(uint32_t id, int status, const char *type, const char *body);
// (in fn, TFN_WEB_REQUEST) the answer comes later, in ms at most (TFN_WEB_TIME comes then)
bool tfn_web_hold(uint32_t id, uint32_t ms);
// (the app or its watcher) the watcher gets TFN_WEB_WAKE for this held request at once
void tfn_web_wake(uint32_t id);

// the address of the app ("http://192.168.1.20/x/ping"; "" with no WiFi) and its key ("K7QM-2F9D-XH4P-T3WN"); the
// length, 0 = none. tfn_web_key_new(): a new key, the old one ends at once.
int tfn_web_url(char *out, int max);
int tfn_web_key(char *out, int max);
bool tfn_web_key_new(void);

// THE SHARED MEMORY of an app and its watcher (they are two files, each with its own variables): one block of n bytes
// (32 KB at most), all zeros at first, the same for both. It stays until the restart of the board; a new version of the
// app gets a new block. The app runs on core 0 and the watcher on core 1: change it with atomic flags. NULL = no memory.
void *tfn_shared(size_t n);
