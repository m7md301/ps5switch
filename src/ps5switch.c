/* ps5switch — a self-contained payload that switches between installed titles.
 *
 *   http://<console>:8080/         the page (embedded, no files on disk)
 *   /status                        {"<app id>": true|false, ...}
 *   /switch?target=<app id>        launches that app's title
 *   /apps                          the configured app list
 *   /quit                          stops the payload
 *
 * Apps come from /data/ps5switch/apps.conf, one per line:
 *   id|TITLE_ID|port|probe_path|label|emoji
 * Without that file the two AI titles below are used.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define CONFIG_PATH "/data/ps5switch/apps.conf"
#define MAX_APPS 8

typedef struct {
    char id[24];
    char title[16];
    char label[64];
    char emoji[16];
    char path[64];
    int port;
} App;

static App apps[MAX_APPS];
static int app_count;

typedef struct {
    uint32_t sz;
    uint32_t user_id;
    uint32_t app_opt;
    uint64_t crash_report;
    uint32_t check_flag;
} LncAppParam;

int sceUserServiceInitialize(void *);
int sceUserServiceGetForegroundUser(int *);
int sceLncUtilLaunchApp(const char *, const char **, LncAppParam *);

static void add_defaults(void) {
    app_count = 0;
    App *a = &apps[app_count++];
    strcpy(a->id, "llm");
    strcpy(a->title, "PPSA99575");
    strcpy(a->label, "نموذج لغوي");
    strcpy(a->emoji, "💬");
    strcpy(a->path, "/v1/models");
    a->port = 8081;

    a = &apps[app_count++];
    strcpy(a->id, "image");
    strcpy(a->title, "PPSA99576");
    strcpy(a->label, "نموذج صور");
    strcpy(a->emoji, "🎨");
    strcpy(a->path, "/");
    a->port = 7860;
}

static void trim(char *s) {
    char *p = s;
    size_t n;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    n = strlen(s);
    while (n && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ' || s[n-1] == '\t')) s[--n] = 0;
}

/* id|TITLE|port|path|label|emoji ; '#' starts a comment line */
static void load_apps(void) {
    FILE *f = fopen(CONFIG_PATH, "r");
    char line[512];
    add_defaults();
    if (!f) return;
    app_count = 0;
    while (fgets(line, sizeof line, f) && app_count < MAX_APPS) {
        char *fields[6];
        char *p = line;
        int n = 0;
        trim(line);
        if (!line[0] || line[0] == '#') continue;
        fields[n++] = p;
        while (n < 6) {
            char *bar = strchr(p, '|');
            if (!bar) break;
            *bar = 0;
            p = bar + 1;
            fields[n++] = p;
        }
        if (n < 5) continue;
        App *a = &apps[app_count];
        memset(a, 0, sizeof *a);
        snprintf(a->id, sizeof a->id, "%s", fields[0]);
        snprintf(a->title, sizeof a->title, "%s", fields[1]);
        a->port = atoi(fields[2]);
        snprintf(a->path, sizeof a->path, "%s", fields[3]);
        snprintf(a->label, sizeof a->label, "%s", fields[4]);
        if (n > 5) snprintf(a->emoji, sizeof a->emoji, "%s", fields[5]);
        if (!a->id[0] || a->port <= 0 || a->port > 65535) continue;
        trim(a->id); trim(a->title); trim(a->path); trim(a->label); trim(a->emoji);
        if (!a->title[0]) continue;
        app_count++;
    }
    fclose(f);
    if (!app_count) add_defaults();
}

static void json_escape(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (; *in && o + 8 < cap; in++) {
        unsigned char c = (unsigned char)*in;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c < 0x20) { o += (size_t)snprintf(out + o, cap - o, "\\u%04x", c); }
        else out[o++] = (char)c;
    }
    out[o] = 0;
}

static const char PAGE[] =
"<!doctype html><html lang=\"ar\" dir=\"rtl\"><head><meta charset=\"utf-8\">"
"<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>PS5 Switch</title>"
"<style>body{margin:0;min-height:100vh;display:flex;align-items:center;justify-content:center;"
"background:radial-gradient(1200px 600px at 50% -10%,#1d2a4a,#0b0f18 60%);color:#e8ecf5;"
"font-family:system-ui,-apple-system,\"Segoe UI\",Roboto,sans-serif}"
".w{width:min(92vw,560px);padding:24px}h1{font-size:22px;margin:0 0 4px}"
"p.s{margin:0 0 22px;color:#93a0b8;font-size:14px}.g{display:grid;grid-template-columns:1fr 1fr;gap:14px}"
"button{border:1px solid #2b3a5c;background:#121a2b;color:#e8ecf5;border-radius:16px;padding:22px 14px;"
"font-size:16px;font-weight:600;cursor:pointer;transition:.15s}"
"button b{display:block;font-size:30px;margin-bottom:8px}button:hover{border-color:#4a6ea8;background:#18233a}"
"button:disabled{opacity:.45;cursor:wait}.st{margin-top:22px;display:flex;gap:18px;font-size:14px;color:#aab6cc;flex-wrap:wrap}"
".d{display:inline-block;width:9px;height:9px;border-radius:50%;background:#404b60;margin-left:6px}"
".d.on{background:#3ddc84;box-shadow:0 0 10px #3ddc84}.d.off{background:#e05a5a}"
"#l{margin-top:16px;font:12px/1.6 ui-monospace,monospace;color:#8fa3c4;white-space:pre-wrap;min-height:3em}"
"</style></head><body><div class=\"w\"><h1>PS5 Switch</h1>"
"<p class=\"s\">بدّل بين التطبيقات المثبتة — من أي جهاز على الشبكة</p>"
"<div class=\"g\" id=\"g\"></div><div class=\"st\" id=\"s\"></div><div id=\"l\"></div></div>"
"<script>let APPS=[];const log=m=>document.getElementById('l').textContent=m;"
"async function ref(){try{const j=await (await fetch('/status')).json();"
"for(const a of APPS){const e=document.getElementById('d-'+a.id);if(e)e.className='d '+(j[a.id]?'on':'off');}}catch(e){}}"
"async function go(t){const bs=[...document.querySelectorAll('button')];bs.forEach(b=>b.disabled=true);"
"const a=APPS.find(x=>x.id===t);log('switching to '+(a?a.label:t)+' …');"
"try{const r=await fetch('/switch?target='+encodeURIComponent(t));const j=await r.json();"
"if(!j.ok)throw new Error(j.error||'failed');log('launched. waiting for the app…');"
"for(let i=0;i<60;i++){await new Promise(r=>setTimeout(r,2000));"
"const s=await (await fetch('/status')).json();if(s[t]){log('ready ✅');break;}}}"
"catch(e){log('failed: '+e.message)}bs.forEach(b=>b.disabled=false);ref();}"
"async function init(){try{APPS=await (await fetch('/apps')).json();}catch(e){APPS=[];}"
"const g=document.getElementById('g'),s=document.getElementById('s');"
"for(const a of APPS){const b=document.createElement('button');b.id='b-'+a.id;"
"b.innerHTML='<b>'+(a.emoji||'▶️')+'</b>'+a.label+'<br><small>'+(a.title||'')+' · '+a.port+'</small>';"
"b.onclick=()=>go(a.id);g.appendChild(b);"
"s.insertAdjacentHTML('beforeend','<span>'+a.label+'<span class=\"d\" id=\"d-'+a.id+'\"></span></span>');}"
"ref();setInterval(ref,5000);}init();</script></body></html>";

static void reply(int fd, int code, const char *ctype, const char *body, size_t len) {
    char head[320];
    const char *reason = code == 200 ? "OK" : code == 404 ? "Not Found" : code == 400 ? "Bad Request" : "Error";
    int n = snprintf(head, sizeof head,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nConnection: close\r\n\r\n", code, reason, ctype, len);
    send(fd, head, n, 0);
    if (len) send(fd, body, len, 0);
}

/* any HTTP answer from the local port means the app is up */
static int probe(int port, const char *path) {
    struct sockaddr_in sa;
    struct timeval tv = {0, 400000};
    char buf[256], req[384];
    int sk, n;
    if ((sk = socket(AF_INET, SOCK_STREAM, 0)) < 0) return 0;
    setsockopt(sk, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(sk, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(sk, (struct sockaddr *)&sa, sizeof sa) < 0) { close(sk); return 0; }
    n = snprintf(req, sizeof req,
        "GET %s HTTP/1.1\r\nHost: localhost:%d\r\nConnection: close\r\n\r\n",
        path[0] ? path : "/", port);
    send(sk, req, n, 0);
    n = recv(sk, buf, sizeof buf, 0);
    close(sk);
    return n > 0;
}

static int launch(const char *title) {
    int user = -1;
    LncAppParam p;
    sceUserServiceInitialize(0);
    if (sceUserServiceGetForegroundUser(&user) != 0) return -1;
    memset(&p, 0, sizeof p);
    p.sz = sizeof p;
    p.user_id = (uint32_t)user;
    int rc = sceLncUtilLaunchApp(title, NULL, &p);
    printf("switch: launch %s -> 0x%08x\n", title, (unsigned)rc);
    return rc;
}

static void handle(int fd) {
    char req[2048];
    int n = recv(fd, req, sizeof req - 1, 0);
    if (n <= 0) { close(fd); return; }
    req[n] = 0;

    char method[8] = {0}, path[256] = {0};
    if (sscanf(req, "%7s %255s", method, path) != 2) { reply(fd, 400, "text/plain", "bad", 3); close(fd); return; }

    if (!strcmp(path, "/") || !strncmp(path, "/?", 2)) {
        reply(fd, 200, "text/html; charset=utf-8", PAGE, strlen(PAGE));
    } else if (!strncmp(path, "/quit", 5)) {
        const char *b = "{\"ok\":true}";
        reply(fd, 200, "application/json", b, strlen(b));
        close(fd);
        printf("ps5switch: quit requested\n");
        exit(0);
    } else if (!strncmp(path, "/apps", 5)) {
        char body[2048];
        size_t o = 0;
        char esc[160];
        o += (size_t)snprintf(body + o, sizeof body - o, "[");
        for (int i = 0; i < app_count && o < sizeof body - 200; i++) {
            App *a = &apps[i];
            json_escape(a->label, esc, sizeof esc);
            o += (size_t)snprintf(body + o, sizeof body - o,
                "%s{\"id\":\"%s\",\"label\":\"%s\",\"emoji\":\"%s\",\"title\":\"%s\",\"port\":%d}",
                i ? "," : "", a->id, esc, a->emoji, a->title, a->port);
        }
        o += (size_t)snprintf(body + o, sizeof body - o, "]");
        reply(fd, 200, "application/json", body, o);
    } else if (!strncmp(path, "/status", 7)) {
        char body[512];
        size_t o = 0;
        o += (size_t)snprintf(body + o, sizeof body - o, "{");
        for (int i = 0; i < app_count; i++) {
            int up = probe(apps[i].port, apps[i].path);
            o += (size_t)snprintf(body + o, sizeof body - o, "%s\"%s\":%s",
                i ? "," : "", apps[i].id, up ? "true" : "false");
        }
        o += (size_t)snprintf(body + o, sizeof body - o, "}");
        reply(fd, 200, "application/json", body, o);
    } else if (!strncmp(path, "/switch?target=", 15)) {
        char id[24];
        App *found = NULL;
        snprintf(id, sizeof id, "%s", path + 15);
        char *amp = strchr(id, '&');
        if (amp) *amp = 0;
        for (int i = 0; i < app_count; i++) if (!strcmp(apps[i].id, id)) { found = &apps[i]; break; }
        if (!found) {
            const char *b = "{\"ok\":false,\"error\":\"unknown app\"}";
            reply(fd, 400, "application/json", b, strlen(b));
        } else {
            int rc = launch(found->title);
            char b[160];
            int len;
            if (rc == -1) {
                len = snprintf(b, sizeof b, "{\"ok\":false,\"error\":\"no foreground user\"}");
                reply(fd, 200, "application/json", b, len);
            } else {
                len = snprintf(b, sizeof b, "{\"ok\":true,\"rc\":%d}", rc);
                reply(fd, 200, "application/json", b, len);
            }
        }
    } else {
        reply(fd, 404, "text/plain", "not found", 9);
    }
    close(fd);
}

int main(void) {
    struct sockaddr_in sa;
    int one = 1, sk;
    setvbuf(stdout, NULL, _IOLBF, 0);
    load_apps();
    printf("ps5switch: %d app(s) configured\n", app_count);
    for (int i = 0; i < app_count; i++)
        printf("  %s -> %s :%d%s\n", apps[i].id, apps[i].title, apps[i].port, apps[i].path);
    if ((sk = socket(AF_INET, SOCK_STREAM, 0)) < 0) { perror("socket"); return 1; }
    setsockopt(sk, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(8080);
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sk, (struct sockaddr *)&sa, sizeof sa) < 0) { perror("bind 8080"); return 1; }
    listen(sk, 16);
    printf("ps5switch: listening on 8080\n");
    for (;;) {
        int fd = accept(sk, NULL, NULL);
        if (fd < 0) { usleep(50000); continue; }
        handle(fd);
    }
    return 0;
}
