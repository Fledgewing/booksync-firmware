"""HTTP/trust workspaces must follow initial tailnet readiness, not precede it."""
from pathlib import Path
import argparse
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument("--baseline")
args = p.parse_args()
path = "src/booksync/server/bookorbit/Http.cpp"
source = (subprocess.check_output(["git", "show", args.baseline + ":" + path], cwd=root).decode()
          if args.baseline else (root / path).read_text())
a = source.index("  void discardSession() {")
b = source.index("  int request(", a)
helpers = source[a:b]
a = b
b = source.index("    bool acceptGzip = false;", a)
prefix = source[a:b]
code = r'''
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
bool allowed=true, ready=false, allowReady=true, needsTailnet=true, wrongOrder=false;
bool transientLow=false;
unsigned waits=0, trusts=0, errors=0;
std::string hostSeen,urlSeen;
#define LOG_ERR(...) (++errors)
bool permitted(){return allowed;}
void eraseSecret(void* p,size_t n){memset(p,0,n);}
struct Memory {size_t internalFree=65536,internalLargest=32768;};
Memory memorySnapshot(){Memory m;if(transientLow&&!ready)m.internalFree=24000;return m;}
struct Admission {static constexpr size_t minimumFree=32768,minimumLargest=16384;};
struct Catalog {static constexpr size_t MaxPageBytes=1048576;};
struct HttpLogin {std::array<char,1025> origin{};std::array<char,2> authorizationUser{};};
struct HalHttpUpload {size_t size=0;void* read=nullptr;void* context=nullptr;};
bool httpLoginFingerprint(const HttpLogin&,std::array<uint8_t,32>&){return true;}
bool prepareNetworkServer(const char* host){
 ++waits;hostSeen=host;
 if (!needsTailnet) return true;
 if (!allowReady){allowed=false;return false;}
 ready=true;return true;
}
struct Trust {
 void reset(){}
 bool prepare(std::string_view url,bool(*)()){
  ++trusts;urlSeen=url;wrongOrder|=needsTailnet&&!ready;return true;
 }
};
struct Http {void disconnect(){}};
class DeviceHttp {
 Trust trust_;Http http_;
 std::array<uint8_t,32> ownerKey_{},requestKey_{};
 bool catalogSession_=false,ownerKnown_=false,validated_=false,started_=false,resourceFailure_=false;
 public:
 void close(){}
 void release(){ownerKnown_=false;}
HELPERS
PREFIX
    failure.done=true;
    return 200;
  }
};
void reset(){allowed=true;ready=false;allowReady=true;needsTailnet=true;wrongOrder=false;transientLow=false;waits=trusts=errors=0;}
int main(){
 HttpLogin login;strcpy(login.origin.data(),"https://fixture.ts.net:443");
 reset();DeviceHttp first;
 assert(first.request(login,"GET","/koreader/plugin/catalog/dashboard",{},4096,{})==200);
 assert(!wrongOrder && waits==1 && trusts==1);
 assert(hostSeen=="https://fixture.ts.net:443" && urlSeen=="https://fixture.ts.net:443/api/v1/koreader/plugin/catalog/dashboard");
 reset();transientLow=true;DeviceHttp transient;
 assert(transient.request(login,"GET","/koreader/plugin/catalog/dashboard",{},4096,{})==200);
 assert(!wrongOrder && ready && trusts==1); // Control's temporary low point is allowed to drain first.
 reset();allowReady=false;DeviceHttp canceled;
 assert(canceled.request(login,"GET","/koreader/plugin/catalog/dashboard",{},4096,{})==0);
 assert(!trusts && !errors); // Cancel while waiting allocates neither trust nor HTTP.
 reset();needsTailnet=false;DeviceHttp publicServer;
 strcpy(login.origin.data(),"https://fixture.example");
 assert(publicServer.request(login,"GET","/health",{},4096,{})==200);
 assert(!ready && trusts==1 && !wrongOrder);
}
'''.replace("HELPERS", helpers).replace("PREFIX", prefix)
with tempfile.TemporaryDirectory(prefix="http-preflight-") as directory:
    work = Path(directory)
    (work / "test.cpp").write_text(code)
    subprocess.run(["c++", "-std=c++20", str(work / "test.cpp"), "-o", str(work / "test")], check=True)
    result = subprocess.run([str(work / "test")], cwd=work)
    raise SystemExit(result.returncode if not args.baseline or result.returncode else 1)
