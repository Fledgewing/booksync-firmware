"""Execute the production copy-error classifier with operation evidence."""
from pathlib import Path
import sys,subprocess,tempfile
root=Path(__file__).resolve().parents[3]
source=Path(sys.argv[1]).read_text() if len(sys.argv)>1 else (root/'src/booksync/server/bookorbit/LiveCopies.cpp').read_text()
a=source.index('DownloadError error() const override {');b=source.index('}',a)+1
code='''#include <cassert>
enum class DownloadError { Unavailable, Busy, Memory, Authentication, Edition };
struct Base { virtual DownloadError error() const=0; };
struct Http { bool memory=false, started=false; bool resourceFailure() const {return memory;} bool requestStarted() const {return started;} };
struct Copy:Base { Http http; DownloadError failure=DownloadError::Unavailable;
'''+source[a:b]+'''\n};
int main() {
 Copy copy;
 copy.http.memory=true;
 assert(copy.error()==DownloadError::Memory);
 copy.http.memory=false;
 assert(copy.error()==DownloadError::Busy); // Local preflight never blames connectivity.
 copy.http.started=true;
 assert(copy.error()==DownloadError::Unavailable);
 copy.http.started=false;
 for(auto failure:{DownloadError::Authentication,DownloadError::Edition}) {
  copy.failure=failure;assert(copy.error()==failure);
 }
}
'''
code='#include <initializer_list>\n'+code
with tempfile.TemporaryDirectory(prefix='copy-error-') as d:
 p=Path(d);(p/'test.cpp').write_text(code)
 subprocess.run(['c++','-std=c++17',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
print('Production copy errors: memory, preflight, attempted transport and known proof errors PASS')
