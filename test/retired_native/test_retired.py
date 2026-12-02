#!/usr/bin/env python3
"""Compile production theme selection and HTTP registration with host-only ports.

Extract the actual guarded blocks, rather than duplicating route/policy logic.
The fake WebDAV serves every SD path, making a missing retired-path exclusion
observable even when a matching file exists. No network/device access occurs.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]  # installed in test/retired_native


def function(source, signature):
    start = source.index(signature)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


def routes():
    source = (ROOT / 'src/network/CrossPointWebServer.cpp').read_text()
    registration = source.split('  // Setup routes\n', 1)[1].split('  server->begin();', 1)[0]
    middleware = source.split('    server->addMiddleware([](WebServer& request, Middleware::Callback next) {', 1)[1].split('\n    });', 1)[0]
    dav = (ROOT / 'src/network/WebDAVHandler.cpp').read_text()
    methods = sorted(set(re.findall(r'\bHTTP_[A-Z]+\b', registration + dav)))
    handlers = sorted(set(re.findall(r'\b(handle\w+)\(', registration)) - {'handleNotFound'})
    declarations = '\n'.join('  template<class... Args> void ' + name + '(Args&&...) { server->status = 200; }'
                             for name in handlers)
    return r'''
#include <RetiredNativeCapabilities.h>
#include <cassert>
#include <functional>
#include <memory>
#include <string>
#include <vector>
using String = std::string;
enum HTTPMethod { ''' + ','.join(methods) + r''' };
struct WebServer {
  struct Route { String path; HTTPMethod method; std::function<void()> callback; };
  std::vector<Route> routes;
  std::function<void()> missing;
  String path;
  HTTPMethod verb = HTTP_GET;
  int status = 0;
  template<class... Args> void on(const char* p, HTTPMethod m, std::function<void()> fn, Args&&...) {
    routes.push_back({p,m,fn});
  }
  void onNotFound(std::function<void()> fn) { missing=fn; }
  void collectHeaders(const char**, int) {}
  template<class T> void addHandler(T* handler) { delete handler; }
  HTTPMethod method() const { return verb; }
  String uri() const { return path; }
  String header(const char*) { return "foreign.invalid"; }
  void sendHeader(const char*, const String&, bool) {}
  void send(int code, const char*, const String&) { status=code; }
};
namespace UrlUtils { bool isForeignHost(const char*) { return true; } }
struct IP { String toString() const { return "192.168.4.1"; } };
struct WifiPort { IP softAPIP() const { return {}; } } WiFi;
namespace webtransfer {
bool rejectMutationDuringWebSocketUpload(WebServer&) { return false; }
}
struct WebDAVHandler {
  bool canHandle(WebServer&, HTTPMethod, const String&);
  bool canRaw(WebServer&, const String&);
};
''' + function(dav, 'bool WebDAVHandler::canHandle(') + '\n' + function(
        dav, 'bool WebDAVHandler::canRaw(') + '\nbool captive(WebServer& request, std::function<bool()> next) {' + middleware + '\n}\n' + r'''
struct CrossPointWebServer {
  std::unique_ptr<WebServer> server = std::make_unique<WebServer>();
  int upload = 0;
''' + declarations + r'''
  void handleNotFound() const;
  void begin() {
''' + registration + r'''
  }
};
''' + function(source, 'void CrossPointWebServer::handleNotFound() const') + r'''
int main() {
  CrossPointWebServer host;
  host.begin();
  WebDAVHandler dav;
  // These independent expected URLs must stay absent from actual registration.
  const char* retired[] = {"/plugin-host.js", "/api/plugins", "/plugin", "/plugins-run",
    "/api/plugin-jobs", "/api/plugin-jobs/claim", "/api/plugin-jobs/complete", "/api/plugin-jobs/status",
    "/api/crypto", "/api/fetch", "/api/book-key", "/api/plugin-fs", "/api/opds", "/api/opds/delete"};
  const HTTPMethod verbs[] = {HTTP_GET, HTTP_HEAD, HTTP_POST, HTTP_PUT, HTTP_DELETE, HTTP_OPTIONS,
    HTTP_PROPFIND, HTTP_MKCOL, HTTP_MOVE, HTTP_COPY, HTTP_LOCK, HTTP_UNLOCK};
  for (auto path : retired) for (auto verb : verbs) {
    host.server->path=path;
    host.server->verb=verb;
    host.server->status=0;
    for (const auto& route : host.server->routes) assert(route.path != path);
    assert(!dav.canRaw(*host.server,path));
    captive(*host.server, [&] {
      if (dav.canHandle(*host.server,verb,path)) host.server->send(200,"text/plain","SD file exists");
      else host.server->missing();
      return true;
    });
    assert(host.server->status==404);
  }
  // Ordinary foreign-host navigation still gets the existing captive redirect.
  host.server->verb=HTTP_GET;
  host.server->path="/ordinary-page";
  captive(*host.server, [] { return false; });
  assert(host.server->status==302);
  // Positive controls: native Settings and normal SD WebDAV remain available.
  for (auto path : {"/settings", "/api/settings"}) {
    bool found=false;
    for (const auto& route : host.server->routes) if (route.path==path && route.method==HTTP_GET) {
      route.callback(); found=true; assert(host.server->status==200);
    }
    assert(found);
  }
  host.server->verb=HTTP_PUT;
  assert(dav.canHandle(*host.server,HTTP_GET,"/existing-on-sd.epub"));
  assert(dav.canRaw(*host.server,"/existing-on-sd.epub"));
}
'''


def themes():
    header = (ROOT / 'src/CrossPointSettings.h').read_text()
    enum = re.search(r'enum UI_THEME\s*\{.*?\};', header, re.S).group()
    source = (ROOT / 'src/components/UITheme.cpp').read_text()
    return r'''
#include <RetiredNativeCapabilities.h>
#include <cassert>
#include <memory>
struct CrossPointSettings {
''' + enum + r'''
  unsigned char uiTheme = LYRA;
} SETTINGS;
#define LOG_DBG(...) ((void)0)
#define LOG_ERR(...) ((void)0)
struct BaseTheme { virtual ~BaseTheme() = default; virtual int id() const { return 0; } };
struct LyraTheme : BaseTheme { int id() const override { return 1; } };
namespace BaseMetrics { constexpr int values=0; }
namespace LyraMetrics { constexpr int values=1; }
// Deliberately no retired theme classes: any live constructor fails compilation.
struct UITheme {
  std::unique_ptr<BaseTheme> currentTheme = std::make_unique<LyraTheme>();
  const int* currentMetrics = &LyraMetrics::values;
  unsigned rebuilds=0;
  bool supportsCoverGrid() { return false; }
  void rebuildMetricVariants() { ++rebuilds; }
  void setTheme(CrossPointSettings::UI_THEME);
};
''' + function(source, 'void UITheme::setTheme(') + r'''
int main() {
  using T = CrossPointSettings::UI_THEME;
  // Saved settings from every removed theme boot repeatedly into Lyra with
  // matching metrics and normalized in-memory identity, without settings I/O.
  for (auto theme : {T::ROUNDEDRAFF,T::MINIMAL,T::DASHBOARD,T::LYRA_3_COVERS,T::LYRA_CAROUSEL}) {
    UITheme ui;
    SETTINGS.uiTheme=theme;
    for (int boot=0;boot<2;++boot) {
      ui.setTheme(static_cast<T>(SETTINGS.uiTheme));
      assert(SETTINGS.uiTheme==T::LYRA);
      assert(ui.currentTheme->id()==1 && ui.currentMetrics==&LyraMetrics::values);
      assert(ui.rebuilds==unsigned(boot+1));
    }
  }
  UITheme ui;
  SETTINGS.uiTheme=T::CLASSIC;
  ui.setTheme(T::CLASSIC);
  assert(ui.currentTheme->id()==0 && ui.currentMetrics==&BaseMetrics::values);
  assert(SETTINGS.uiTheme==T::CLASSIC);
  ui.setTheme(T::LYRA);
  assert(ui.currentTheme->id()==1);
  ui.setTheme(T::COVER_GRID);
  assert(ui.currentTheme->id()==1);
}
'''


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cxx',default='c++')
    args=parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='retired-native-') as directory:
        for name, text in [('routes', routes()), ('routes-simulator', routes()), ('themes', themes())]:
            source=Path(directory)/(name+'.cpp')
            binary=source.with_suffix('')
            source.write_text(text)
            subprocess.run([args.cxx,'-std=c++20','-Wall','-Wextra','-Werror','-I',str(ROOT/'include'),
                            *(['-DSIMULATOR'] if name == 'routes-simulator' else []),
                            str(source),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)
            print(name+': PASS',flush=True)


if __name__=='__main__':
    main()
