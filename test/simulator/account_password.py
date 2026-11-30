#!/usr/bin/env python3
"""C6: production manual adapter + real HTTP/native routes + existing store/UI."""
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json,os,subprocess,sys,tempfile,threading,time,socket,hashlib
from presentation_kit import check_geometry
root=Path(__file__).resolve().parents[2]
profile=sys.argv[1]
assert profile in ('x4-pro-simulator','x4-classic-simulator','simulator-X3')
out=Path(sys.argv[2]).resolve();out.mkdir(parents=True,exist_ok=True)
password='C6-test-password';access='C6-fixture-access-private';refresh='C6-fixture-refresh-private'
state={'mode':'in','trace':[]}
credentials={'accessToken':access,'refreshToken':refresh,'accessTokenExpiresAt':'2026-11-29T12:15:00.000Z','refreshTokenExpiresAt':'2026-12-06T12:00:00.000Z','sessionId':12,'user':{'id':42,'active':True,'settings':{'ignored':[True,None,12]}}}
class Handler(BaseHTTPRequestHandler):
 def log_message(self,*_):pass
 def reply(self,status,body,truncate=False):
  payload=json.dumps(body).encode();self.send_response(status);self.send_header('Content-Length',str(len(payload)+(100 if truncate else 0)));self.end_headers()
  try:self.wfile.write(payload)
  except (BrokenPipeError,ConnectionResetError):pass
  self.close_connection=True
 def do_POST(self):
  mode=state['mode'];body=json.loads(self.rfile.read(int(self.headers.get('Content-Length','0'))))
  assert not self.headers.get('x-auth-user') and not self.headers.get('x-auth-key')
  if self.path=='/api/v1/auth/login':
   assert body=={'clientKind':'native','deviceLabel':'BookSync','username':'reader','password':password}
   status=401 if mode=='failed' and not any(r['path']==self.path for r in state['trace']) else 404 if mode=='old' else 302 if mode=='redirect' else 200
   state['trace'].append({'method':'POST','path':self.path,'status':status})
   if mode in ('busy','cancel'):
    state['signal'].write_text('request-started');time.sleep(2)
   self.reply(status,{} if mode=='malformed' else credentials,mode=='truncated')
  elif self.path=='/api/v1/auth/refresh':
   assert body=={'refreshToken':refresh} and not self.headers.get('Authorization')
   status=401 if mode=='expired' else 200
   state['trace'].append({'method':'POST','path':self.path,'status':status})
   response=dict(credentials);response.pop('user');self.reply(status,response)
  else:raise AssertionError('unexpected native route')
 def do_GET(self):
  assert self.path=='/api/v1/auth/me' and self.headers.get('Authorization')=='Bearer '+access
  prior=sum(r['path']==self.path for r in state['trace'])
  status=401 if state['mode']=='expired' or (state['mode']=='refresh' and prior==0) else 200
  state['trace'].append({'method':'GET','path':self.path,'status':status})
  self.reply(status,{'id':42,'active':True,'settings':{'ignored':'value'}})
server=ThreadingHTTPServer(('127.0.0.1',0),Handler);threading.Thread(target=server.serve_forever,daemon=True).start()
try:
 with tempfile.TemporaryDirectory(prefix='booksync-native-account-') as directory:
  directory=Path(directory)
  successful=None
  for mode in ('out','manual','busy','in','failed','old','expired','cancel','malformed','redirect','truncated','resume','refresh','corrupt','origin-tamper'):
   state['mode']=mode;state['trace']=[]
   sd=directory/mode/'fs_';(sd/'.crosspoint').mkdir(parents=True)
   credential=sd/'.crosspoint/koreader.json'
   if mode in ('resume','refresh','corrupt','origin-tamper'):
    seed=json.loads(successful)
    if mode=='corrupt':seed['accountSession']['version']=999
    if mode=='origin-tamper':seed['accountSession']['server']='http://127.0.0.1:1'
    credential.write_bytes(successful) if mode in ('resume','refresh') else credential.write_text(json.dumps(seed))
   else:credential.write_text(json.dumps({'cfgVersion':3,'username':'','password_obf':'','serverUrl':'https://unchanged.invalid','matchMethod':1,'sendMetadata':False,'serverType':2,'headers':[]}))
   state['signal']=sd/'started.flag'
   before=credential.read_bytes()
   geometry=out/(mode+'-geometry.txt');geometry.write_text('')
   env=dict(os.environ,SDL_VIDEODRIVER='dummy',SDL_AUDIODRIVER='dummy',CROSSPOINT_SIM_SD=str(sd),BOOKSYNC_ACCOUNT_PASSWORD=mode,BOOKSYNC_ACCOUNT_ORIGIN=f'http://127.0.0.1:{server.server_port}',BOOKSYNC_ACCOUNT_CAPTURE=str(out),BOOKSYNC_KIT_GEOMETRY=str(geometry))
   started=time.monotonic()
   result=subprocess.run([str(root/'.pio/build'/profile/'program')],cwd=sd.parent,env=env,capture_output=True,text=True,timeout=120)
   logs=result.stdout+result.stderr
   assert all(secret not in logs for secret in (password,access,refresh)), 'secret leaked to logs'
   (out/(mode+'.log')).write_text(logs)
   assert result.returncode==0 and 'C6 live native password PASS' in logs, f'{profile}/{mode}: see {out/(mode+".log")}'
   check_geometry(geometry)
   saved=json.loads(credential.read_text())
   assert saved['serverUrl']=='https://unchanged.invalid' and saved['username']=='' and saved['matchMethod']==1
   for path in sd.rglob('*'):
    if path.is_file():assert all(secret.encode() not in path.read_bytes() for secret in (password,access,refresh)), 'plaintext credential persisted'
   if mode in ('out','manual','busy','in','resume','refresh','failed','expired'):
    assert 'accountSession' in saved and 'access_obf' in saved['accountSession'] and 'refresh_obf' in saved['accountSession']
   elif mode in ('corrupt','origin-tamper'):assert credential.read_bytes()==before, 'unreadable session overwritten'
   else:assert 'accountSession' not in saved
   if mode=='in':successful=credential.read_bytes()
   if mode=='resume':assert credential.read_bytes()==before, 'valid session check wrote credentials'
   if mode=='cancel':assert state['trace'], 'cancellation did not reach the actual HTTP server'
   if mode=='failed':assert [r['status'] for r in state['trace']]==[401,200]
   if mode=='expired':assert any(r['path'].endswith('/auth/refresh') and r['status']==401 for r in state['trace'])
   if mode=='refresh':assert [r['path'] for r in state['trace']]==['/api/v1/auth/me','/api/v1/auth/refresh','/api/v1/auth/me']
   (out/(mode+'-receipt.json')).write_text(json.dumps({'mode':mode,'profile':profile,'http':state['trace'],'seconds':round(time.monotonic()-started,3),'credential_file':'/.crosspoint/koreader.json','plaintext_absent':True},indent=2)+'\n')
   print(profile,mode,'PASS',flush=True)
  assert len(list(out.glob('account-*.pgm')))==7
finally:server.shutdown();server.server_close()
print('C6 live native password: seven non-phone states, Back, restart, refresh, expiry, errors and cancellation PASS')
