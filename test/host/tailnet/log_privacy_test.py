#!/usr/bin/env python3
"""Guard private request values at firmware log sinks, including multiline calls."""
from pathlib import Path
import re, sys
pat=re.compile(r'\b(?:LOG_(?:ERR|INF|DBG)|TLOG[IEW]|ESP_LOG[EWIDV]|tailnet_log_emit|Serial\.(?:printf|println))\s*\(')
strings=re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|//[^\n]*|/\*[\s\S]*?\*/')
def calls(s):
 masked=strings.sub(lambda m:' '*(len(m[0])),s)
 for m in pat.finditer(masked):
  level=1;i=m.end()
  while i<len(masked) and level:
   level+=(masked[i]=='(')-(masked[i]==')');i+=1
  yield m.start(),i,s[m.start():i],masked[m.start():i]

private = '\\b(?:\\w*(?:url|username|userkey|deviceid|device_id|readerid|reader_id|hostname|nodename|ssid)\\w*|url\\w*|hostname|nodename|ssid|IP_ARGS|addrStr|addr|passkey|responseBody|rawResponse|authResponse|preview|msg)\\b|redirect\\.host'
private = re.compile(private, re.I)

def violations(source):
 def sensitive(call, masked):
  formats = re.findall(r'"(?:\\.|[^"\\])*"', call)
  labeled = any(re.search(r'server_url|username|userkey|device[_ ]?id|reader[_ ]?id|password|secret|token|preview=', f, re.I) and re.search(r'%[-+0-9.*]*s', f) for f in formats)
  return (private.search(masked) or '%u.%u.%u.%u' in call or labeled) and 'controlsSettings' not in call
 return [call for _,_,call,masked in calls(source) if sensitive(call, masked)]
# Synthetic negative controls: no real request values enter these fixtures.
assert violations('LOG_ERR("T", "failed %s", server_url.c_str());')
assert violations('LOG_INF("T", "failed %s",\n credentials.username);')
assert violations('TLOGW("device %s", device_id);')
assert violations('LOG_ERR("T", "key %s", userkey);')
assert violations('LOG_ERR("T", "userkey=%s", alias);')
assert violations('LOG_ERR("T", "malformed reply %s", preview);')
assert not violations('LOG_ERR("T", "Catalog stopped: %u", unsigned(error));')
root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[3]
failures = []
count = 0
for folder in ('src', 'lib', 'tailnet/shim', 'freeink-sdk/libs'):
 for path in (root / folder).rglob('*'):
  if path.suffix not in ('.cpp', '.c', '.h') or 'simulator' in path.parts or 'test' in path.parts: continue
  source = path.read_text(errors='replace')
  count += len(list(calls(source)))
  failures += [str(path.relative_to(root)) + ': ' + call for call in violations(source)]
  storage_sinks = ('BookReadingStats.cpp','ReadingSessionJournal.cpp','InPlaceFileWrite.h','DownloadFileSwap.h','FilePublication.h','StatsStorage.cpp','GlobalReadingStats.cpp','StatsBackup.cpp','TwoSlotFile.h',
                   'HalStorage.cpp','OwnedFileSwap.h','FsHelpers.cpp','PersistableStore.cpp','SDCardManager.cpp')
  if path.name in storage_sinks:
   failures += [str(path.relative_to(root)) + ': identity-bearing path at storage sink' for _,_,call,_ in calls(source)
                if re.search(r'%[-+0-9.*]*s',call)]
  storage_sinks = ('StatsStorage.cpp','GlobalReadingStats.cpp','StatsBackup.cpp','TwoSlotFile.h',
                   'HalStorage.cpp','OwnedFileSwap.h','FsHelpers.cpp','PersistableStore.cpp','SDCardManager.cpp')
  if path.name in storage_sinks:
   failures += [str(path.relative_to(root)) + ': identity-bearing path at storage sink' for _,_,call,_ in calls(source)
                if re.search(r'%[-+0-9.*]*s',call)]
if failures: raise SystemExit('\n'.join(failures))
print(f'Privacy guard PASS: {count} firmware log calls; synthetic leak controls rejected')
