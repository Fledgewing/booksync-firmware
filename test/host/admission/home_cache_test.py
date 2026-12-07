"""Exercise production Home cache hooks for stacked and current activities."""

import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[3]


def method(source, signature):
    start = source.index(signature)
    brace = source.index("{", start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


shell = (root / "src/booksync/system/Bootstrap.cpp").read_text()
manager = (root / "src/activities/ActivityManager.cpp").read_text()
code = r"""
#include <cassert>
#include <memory>
#include <vector>
#define LOG_ERR(...) ((void)0)
template<typename T,typename... A> auto makeUniqueNoThrow(A&&... a){return std::make_unique<T>(std::forward<A>(a)...);}
struct WidgetHost { struct Page { unsigned char page; } value{3}; explicit WidgetHost(int&){}; auto page(){return value;} void enter(unsigned char page){value.page=page;} };
struct RenderLock {~RenderLock(){}};
bool networkBusy=false;
struct Admission {bool busy(){return networkBusy;}} admission;
Admission& networkAdmission(){return admission;}
struct Activity { virtual ~Activity()=default; virtual void parkNetworkCaches(){} virtual void restoreNetworkCaches(){} };
struct Shell:Activity {
 int library=0; std::unique_ptr<WidgetHost> widgets=std::make_unique<WidgetHost>(library);
 bool childCachesParked=false;
 bool networkCachesParked=false; unsigned char networkPage=0; unsigned updates=0;
 void requestUpdate(){++updates;}
"""
code += (
    method(shell, "  void parkNetworkCaches() override")
    + "\n"
    + method(shell, "  void restoreNetworkCaches() override")
    + "\n"
    + method(shell, "  void parkChildCaches()")
    + "\n"
    + method(shell, "  void restoreChildCaches()")
    + "\n};\n"
)
code += r"""
struct ActivityManager { std::vector<std::unique_ptr<Activity>> stackActivities; std::unique_ptr<Activity> currentActivity; void parkNetworkCaches(); void restoreNetworkCaches(); };
"""
code += (
    method(manager, "void ActivityManager::parkNetworkCaches()")
    + "\n"
    + method(manager, "void ActivityManager::restoreNetworkCaches()")
)
code += r"""
int main(){
 ActivityManager manager; auto home=std::make_unique<Shell>(); auto* ptr=home.get();
 manager.stackActivities.push_back(std::move(home)); manager.currentActivity=std::make_unique<Activity>();
 manager.parkNetworkCaches(); assert(!ptr->widgets && ptr->networkCachesParked && ptr->networkPage==3);
 manager.parkNetworkCaches(); assert(ptr->networkPage==3);
 manager.restoreNetworkCaches(); assert(ptr->widgets && ptr->widgets->page().page==3 && !ptr->networkCachesParked && ptr->updates==1);
 manager.restoreNetworkCaches(); assert(ptr->updates==1);
 ptr->parkChildCaches();assert(!ptr->widgets&&ptr->childCachesParked);
 manager.restoreNetworkCaches();assert(!ptr->widgets); // Covered Home must stay parked.
 ptr->restoreChildCaches();assert(ptr->widgets&&ptr->widgets->page().page==3&&!ptr->childCachesParked);
 ptr->parkChildCaches();networkBusy=true;ptr->restoreChildCaches();assert(!ptr->widgets);
 networkBusy=false;manager.restoreNetworkCaches();assert(ptr->widgets);
 const auto restored=ptr->updates;
 manager.currentActivity=std::move(manager.stackActivities.back()); manager.stackActivities.clear();
 manager.parkNetworkCaches(); assert(!ptr->widgets); manager.restoreNetworkCaches(); assert(ptr->widgets && ptr->updates==restored+1);
}
"""
with tempfile.TemporaryDirectory(prefix="emu012-home-cache-") as directory:
    p = Path(directory)
    (p / "test.cpp").write_text(code)
    subprocess.run(
        [
            "c++",
            "-std=c++20",
            "-Wall",
            "-Wextra",
            "-Werror",
            str(p / "test.cpp"),
            "-o",
            str(p / "test"),
        ],
        check=True,
    )
    subprocess.run([str(p / "test")], check=True)
print(
    "Production Home cache park/restore retains page, works under observer, is idempotent: PASS"
)
