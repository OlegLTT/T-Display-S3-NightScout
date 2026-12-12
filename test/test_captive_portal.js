// Execute the actual embedded portal script against a minimal DOM; no browser dependencies.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const source = fs.readFileSync(path.join(__dirname, '../src/captive_portal.cpp'), 'utf8');
const html = source.match(/R"HTML\(([\s\S]*?)\)HTML"/)[1];
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
const nodes = new Map();
for (const [, id] of html.matchAll(/\bid="([^"]+)"/g)) {
  nodes.set(id, {
    value: '', checked: false, style: {}, listeners: {},
    addEventListener(event, handler) { (this.listeners[event] ||= []).push(handler); }
  });
}
const node = id => nodes.get(id);
const calls = [];
let cfg;
let otaResult = { state:'current',message:'Latest version',progress:0 };
let otaStartError = '';
let uploadMode = 'success';
const uploads = [];
const timeouts = [];
const context = vm.createContext({
  ...Object.fromEntries(nodes), URLSearchParams, console,
  document: { getElementById: id => node(id) || null },
  window: { addEventListener() {}, close() {} },
  setTimeout(handler,delay) { timeouts.push({handler,delay}); },
  setInterval() { throw new Error('The settings page must not poll server thresholds'); },
  FormData: class { append(...entry) { this.entry = entry; } },
  XMLHttpRequest: class {
    upload = {};
    headers = {};
    open(method, url) { this.method=method; this.url=url; }
    setRequestHeader(name,value) { this.headers[name]=value; }
    send(body) {
      assert.equal(node('saveExitBtn').disabled,true);
      assert.equal(node('factoryBtn').disabled,true);
      assert.equal(this.timeout,300000);
      uploads.push({url:this.url,method:this.method,headers:this.headers,body});
      this.upload.onprogress({lengthComputable:true,loaded:50,total:100});
      assert.equal(node('otaProgress').value,47);
      if (uploadMode==='network') { this.onerror(); return; }
      this.status=uploadMode==='success'?200:400;
      this.responseText=JSON.stringify(uploadMode==='success'
        ?{state:'ready',message:'Restarting',progress:100}:{state:'error',message:'Wrong board'});
      this.onload();
    }
  },
  fetch: async (url, options) => {
    calls.push({ url, options });
    assert.ok(['/cfg', '/save', '/reboot', '/exit', '/factory_reset', '/ota/github', '/ota/status'].includes(url));
    if(url.startsWith('/ota/')) {
      assert.equal(options.headers['X-OTA-Token'],'0123456789abcdef0123456789abcdef');
      return {ok:!otaStartError,text:async()=>otaStartError || JSON.stringify(url==='/ota/github'
        ?{state:'checking',message:'Checking'}:otaResult)};
    }
    return { ok: true, json: async () => cfg, text: async () => 'OK' };
  }
});
vm.runInContext(script, context, { filename: 'embedded-captive-portal.js' });
const run = code => vm.runInContext(code, context);
const input = async id => {
  for (const handler of node(id).listeners.input || []) await handler({ target: node(id) });
};
const click = async id => {
  for (const handler of node(id).listeners.click || []) await handler({ currentTarget: node(id) });
};

(async () => {
  // Threshold controls, previews and manual refresh are completely absent.
  assert.equal(/id="(?:boundsCard|band|b[0-3]|nsConnectCard|connectNsBtn|nsConnectStatus|serverBoundsBtn)"/.test(html), false);
  assert.equal(/id="(?:soundAlarmEnabled|nsEnabled\d|nsMinutes\d|nsUseServer|testSoundBtn)"/.test(html), false);
  node('tzSel').options=[{value:'0'}];
  const local = { host: 'server.test', token: 'test-token', wifi: [], tzMin: 0, dst: false,
    batterySource: 0, alarmVolume: 31, soundAlarmSupported: true,
    expiryMinutes: 15, snoozeMinutes: [30,60,90,120] };
  cfg=local;
  // First setup saves all local settings without thresholds or a live Nightscout server.
  await run('loadCfg()');
  assert.equal(node('alarmCard').style.display, '');
  assert.equal(node('host').value, local.host);
  await run('saveOnly()');
  assert.deepEqual(calls.map(call=>call.url), ['/cfg','/save']);
  let form=calls.at(-1).options.body;
  assert.equal(form.get('alarmVolume'), '31');
  assert.equal(form.has('boundsOverride'), false);
  for (let i=0;i<4;++i) assert.equal(form.has('b'+i), false);

  // Local edits, credentials and Wi-Fi drafts are saved through the same form.
  node('alarmVolume').value='64'; await input('alarmVolume');
  node('tzSel').value='60'; node('dst').value='1'; node('batterySource').value='1';
  node('host').value='https://other.test/api/v1/'; node('token').value=' new-token ';
  run("slots=[{ssid:'local-wifi',pass:'local-pass',passDirty:true,hasPass:true}]");
  await run('saveOnly()');
  form=calls.at(-1).options.body;
  assert.equal(form.get('alarmVolume'), '64');
  assert.equal(node('alarmVolumeValue').textContent, '64%');
  assert.equal(form.get('tzOff'), '60');
  assert.equal(form.get('dst'), '1');
  assert.equal(form.get('batterySource'), '1');
  assert.equal(form.get('ssid0'), 'local-wifi');
  assert.equal(form.get('pass0'), 'local-pass');
  assert.equal(form.get('host'), 'other.test');
  assert.equal(form.get('token'), 'new-token');
  assert.equal(form.has('boundsOverride'), false);
  for (let i=0;i<4;++i) assert.equal(form.has('b'+i), false);

  node('alarmVolume').value='0'; await input('alarmVolume');
  await run('saveOnly()');
  assert.equal(calls.at(-1).options.body.get('alarmVolume'), '0');
  assert.equal(node('alarmVolumeValue').textContent, '0%');

  // Exit still restarts after saving, using only local endpoints.
  await click('saveExitBtn');
  await new Promise(resolve=>setImmediate(resolve));
  assert.equal(calls.at(-2).url, '/save');
  assert.equal(calls.at(-1).url, '/reboot');

  // Unsupported sound controls stay hidden without adding threshold controls.
  cfg={...local,soundAlarmSupported:false};
  await run('loadCfg()');
  assert.equal(node('alarmCard').style.display, 'none');
  await run('saveOnly()');
  assert.equal(calls.at(-1).options.body.has('alarmVolume'), false);

  // Both OTA paths use this device's session token and never save or erase settings.
  const ota = {state:'idle',version:'1.1.0',board:'M5Stack',available:true,internet:true,capacity:1966080};
  cfg={...local,ota,otaToken:'0123456789abcdef0123456789abcdef'};
  await run('loadCfg()');
  assert.equal(node('otaCard').style.display,'');
  assert.equal(node('otaUploadBtn').disabled,true);
  assert.equal(node('otaNewVersion').hidden,true);
  cfg={...cfg,ota:{...ota,newVersion:'1.2.0'}};
  await run('loadCfg()');
  assert.match(node('otaVersion').textContent,/1\.1\.0/);
  assert.equal(node('otaNewVersion').textContent,'Доступна новая версия: 1.2.0');
  assert.equal(node('otaNewVersion').hidden,false);
  run("showOta({state:'error',message:'Network error'})");
  assert.equal(node('otaNewVersion').hidden,false,'Keep verified version through temporary errors');
  run("showOta({state:'checking',version:'1.1.0',newVersion:'1.2.1'})");
  assert.match(node('otaNewVersion').textContent,/1\.2\.1/);
  run("showOta({state:'current',version:'1.1.0',newVersion:''})");
  assert.equal(node('otaNewVersion').hidden,true);
  assert.equal(node('otaNewVersion').textContent,'');
  const pendingChecks = timeouts.length;
  cfg={...cfg,ota:{...ota,checkingVersion:true}};
  await run('loadCfg()');
  assert.equal(timeouts.length,pendingChecks+1,'Finish in-flight background check on the open form');
  assert.equal(timeouts.at(-1).delay,750);
  cfg={...cfg,ota}; await run('loadCfg()');
  node('otaFile').files=[{name:'firmware.bin',size:1024}];
  for(const handler of node('otaFile').listeners.change) handler();
  assert.equal(node('otaUploadBtn').disabled,false);
  await click('otaUploadBtn');
  assert.equal(uploads.at(-1).url,'/ota/upload?size=1024');
  assert.equal(uploads.at(-1).headers['X-OTA-Token'],cfg.otaToken);
  assert.equal(uploads.at(-1).body.entry[0],'firmware');
  assert.equal(node('otaProgress').value,100);
  assert.equal(node('saveExitBtn').disabled,true);
  const uploaded=uploads.length;
  await click('otaUploadBtn');
  assert.equal(uploads.length,uploaded,'No duplicate update while reboot is pending');

  await run('loadCfg()');
  uploadMode='wrong-board'; await click('otaUploadBtn');
  assert.equal(node('otaMessage').textContent,'Wrong board');
  assert.equal(node('saveExitBtn').disabled,false);
  uploadMode='network'; await click('otaUploadBtn');
  assert.match(node('otaMessage').textContent,/Wi-Fi/);
  assert.equal(node('otaUploadBtn').disabled,false);
  node('otaFile').files=[{name:'wrong.zip',size:1024}];
  await click('otaUploadBtn');
  assert.equal(uploads.length,uploaded+2,'Reject non-bin files before opening a request');

  const start=calls.length;
  await click('otaGithubBtn');
  assert.deepEqual(calls.slice(start).map(call=>call.url),['/ota/github','/ota/status']);
  assert.equal(calls[start].options.method,'POST');
  assert.equal(node('otaMessage').textContent,'Latest version');
  assert.equal(node('saveExitBtn').disabled,false);
  otaResult={state:'error',message:'Checksum mismatch',progress:10};
  await click('otaGithubBtn');
  assert.equal(node('otaMessage').textContent,'Checksum mismatch');
  assert.equal(node('factoryBtn').disabled,false);
  otaStartError='Internet unavailable'; await click('otaGithubBtn');
  assert.equal(node('otaMessage').textContent,'Internet unavailable');
  assert.equal(node('saveExitBtn').disabled,false);
  otaStartError='';
  cfg={...cfg,ota:{...ota,available:false,capacity:0}};
  await run('loadCfg()');
  assert.equal(node('otaUploadBtn').disabled,true);
  assert.equal(node('otaGithubBtn').disabled,true);
  assert.match(node('otaHint').textContent,/USB/);
  console.log('Portal regression checks passed');
  console.log('OTA portal checks passed: file upload/progress, GitHub update, session token, recovery and legacy layout');
})().catch(error => { console.error(error); process.exitCode=1; });
