#include "net.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>

typedef struct { char* data; size_t n, room, limit; NetProgress* p; } Sink;

static size_t put(char* from, size_t one, size_t count, void* to) {
    Sink* s = to;
    size_t n = one * count;
    if (s->p->stop || n > s->limit - s->n) return 0;
    if (s->n + n > s->room) {
        size_t room = (s->n + n) * 2;
        char* d = realloc(s->data, room);
        if (!d) return 0;
        s->data = d; s->room = room;
    }
    memcpy(s->data + s->n, from, n);
    s->n += n; s->p->got = s->n;
    return n;
}
static int tick(void* to, curl_off_t a, curl_off_t b, curl_off_t c, curl_off_t d) { (void)a; (void)b; (void)c; (void)d; return ((Sink*)to)->p->stop; }

bool net_get(const char* url, size_t limit, char** data, size_t* n, NetProgress* p) {
    Sink s = { NULL, 0, 0, limit, p };
    CURL* c = curl_easy_init();
    if (!c) return false;
    p->got = 0;
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "mk8dx-8p-app/" APP_VERSION);
    curl_easy_setopt(c, CURLOPT_PROTOCOLS, (long)CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS, (long)CURLPROTO_HTTPS);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, put);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &s);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, tick);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &s);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    CURLcode r = curl_easy_perform(c);
    curl_easy_cleanup(c);
    if (r != CURLE_OK || !s.n) { free(s.data); return false; }
    *data = s.data; *n = s.n;
    return true;
}
