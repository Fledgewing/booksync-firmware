#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Exercise the compiled pinned key loader with the explicit provisioning gate."""
from pathlib import Path
import subprocess
import sys
import tempfile
root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root/'tailnet'))
from retained_keys import strict_identity_source
source = strict_identity_source((root/'tailnet/third_party/microlink/components/microlink/src/microlink.c').read_text())
start = source.index('#include "RetainedKeys.h"')
end = source.index('\n/* ============================================================================', start)
call = '((ml->config.auth_key && ml->config.auth_key[0]) ? booksync_provision_keys(ml) : booksync_load_retained_keys(ml))'
assert call in source
fixture = r'''
#include <cassert>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using esp_err_t = int;
using nvs_handle_t = int;
constexpr int ESP_OK=0, ESP_FAIL=-1, NVS_READONLY=0, NVS_READWRITE=1;
#define NVS_NAMESPACE "microlink"
#define NVS_KEY_MACHINE_PRI "machine_pri"
#define NVS_KEY_MACHINE_PUB "machine_pub"
#define NVS_KEY_WG_PRI "wg_private"
#define NVS_KEY_WG_PUB "wg_public"
#define NVS_KEY_DISCO_PRI "disco_pri"
#define NVS_KEY_DISCO_PUB "disco_pub"
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)0)
struct microlink_t {
 struct { const char* auth_key = nullptr; } config;
 uint8_t machine_private_key[32], machine_public_key[32], wg_private_key[32], wg_public_key[32], disco_private_key[32], disco_public_key[32];
};
std::map<std::string,std::vector<uint8_t>> values;
unsigned randoms=0, writes=0;
bool openFailure=false;
void esp_fill_random(void* out, size_t size) { std::memset(out,++randoms,size); }
void x25519_base(uint8_t* out, uint8_t* in, int) { std::memcpy(out,in,32); }
int nvs_open(const char*, int, int* h) { *h=1; return openFailure ? ESP_FAIL : ESP_OK; }
int nvs_get_blob(int, const char* key, void* out, size_t* size) {
 auto it=values.find(key); if (it==values.end() || it->second.size()!=*size) return ESP_FAIL;
 std::memcpy(out,it->second.data(),*size); return ESP_OK;
}
int nvs_set_blob(int,const char* key,const void* in,size_t size) {
 ++writes; const auto* bytes=static_cast<const uint8_t*>(in); values[key]={bytes,bytes+size}; return ESP_OK;
}
int nvs_commit(int) { return ESP_OK; }
void nvs_close(int) {}
'''+source[start:end]+'''
int load(microlink_t* ml) { return '''+call+'''; }
int main() {
 microlink_t ml{};
 assert(load(&ml)!=ESP_OK && randoms==0 && writes==0);
 values["disco_pri"]=std::vector<uint8_t>(32,7);
 values["disco_pub"]=std::vector<uint8_t>(32,8);
 ml.config.auth_key="synthetic-secret";
 assert(load(&ml)==ESP_OK && randoms==2 && writes==6);
 assert(values["disco_pri"]==std::vector<uint8_t>(32,7));
 assert(values["disco_pub"]==std::vector<uint8_t>(32,8));
 ml.config.auth_key=nullptr;
 assert(load(&ml)==ESP_OK && randoms==2 && writes==6);
 values.clear(); openFailure=true; ml.config.auth_key="synthetic-secret";
 assert(load(&ml)!=ESP_OK && randoms==2 && writes==6);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    p = Path(tmp)
    (p/'test.cpp').write_text(fixture)
    subprocess.run(['c++','-std=c++17','-I'+str(root/'tailnet/shim'),str(p/'test.cpp'),'-o',str(p/'test')], check=True)
    result = subprocess.run([str(p/'test')], capture_output=True, check=True)
    assert result.stdout == result.stderr == b''
print('PASS pinned MicroLink: explicit provisioning only, persistent new keys, discovery retained, strict reload, failed-open refusal')
