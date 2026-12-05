"""Compile the production dispatch prefix with a teardown that takes three ticks."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[3]
source = (root / 'src/activities/ActivityManager.cpp').read_text()
start = source.index('void ActivityManager::loop() {')
end = source.index('  static constexpr MappedInputManager::Button buttons[]', start)
prefix = source[start:end]
code = r'''
#include <cassert>
namespace booksync {
void workRecovery() {} void publishRuntimeClock() {} void networkAdmissionTick() {}
}
struct Activity { bool networkEntryRefused = false; };
class ActivityManager {
public:
 enum class PendingAction { None, Push, Pop, Replace };
 PendingAction pendingAction = PendingAction::None;
 bool afterReturnActivity = false, afterReturnOwnerExited = false;
 Activity activity; Activity* currentActivity = &activity;
 unsigned dispatched = 0, drained = 0;
 void processPendingActivities() {
   if (++drained == 3) { pendingAction = PendingAction::None; afterReturnOwnerExited = false; }
 }
 void loop();
};
'''
code += prefix + '  ++dispatched;\n}\n'
code += r'''
int main() {
 for (auto action : {ActivityManager::PendingAction::Push, ActivityManager::PendingAction::Pop,
                     ActivityManager::PendingAction::Replace}) {
   ActivityManager manager; manager.pendingAction = action;
   for (int tick = 0; tick < 3; ++tick) { manager.loop(); assert(!manager.dispatched); }
   manager.loop(); assert(manager.dispatched == 1 && manager.drained == 3);
 }
 ActivityManager deferred;
 deferred.afterReturnActivity = deferred.afterReturnOwnerExited = true;
 for (int tick = 0; tick < 3; ++tick) { deferred.loop(); assert(!deferred.dispatched); }
 deferred.loop(); assert(deferred.dispatched == 1);
 ActivityManager refused; refused.activity.networkEntryRefused = true;
 refused.loop(); assert(!refused.dispatched && refused.drained == 1);
}
'''
code = '#include <initializer_list>\n' + code
with tempfile.TemporaryDirectory(prefix='emu012-navigation-') as directory:
    path = Path(directory)
    (path / 'test.cpp').write_text(code)
    subprocess.run(['c++', '-std=c++20', '-Wall', '-Wextra', '-Werror', str(path / 'test.cpp'),
                    '-o', str(path / 'test')], check=True)
    subprocess.run([str(path / 'test')], check=True)
print('Production pending navigation blocks requester dispatch until teardown: PASS')
