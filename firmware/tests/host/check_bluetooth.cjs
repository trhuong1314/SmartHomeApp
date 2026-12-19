// Chạy parser TypeScript của app với các dòng do firmware C phát trên PC.
const assert = require('node:assert/strict');
const path = require('node:path');
const fs = require('node:fs');
const {execFileSync} = require('node:child_process');
const root = path.resolve(__dirname, '../../..');
const ts = require(path.join(root, 'SmartHomeApp/node_modules/typescript'));
const file = path.join(root, 'SmartHomeApp/src/services/ProtocolParser.ts');
const compiled = ts.transpileModule(fs.readFileSync(file, 'utf8'), {
  compilerOptions: {module: ts.ModuleKind.CommonJS, target: ts.ScriptTarget.ES2020},
});
const api = {};
new Function('exports', compiled.outputText)(api);
const wire = execFileSync(path.join(root, 'firmware/build/host/test_bluetooth.exe'),
  {encoding: 'utf8'});
const [alert, status, ack, nack] = wire.trim().split(/\r?\n/).map(line => api.default.parse(line));
assert.equal(alert.event, 'GAS_ALERT');
assert.equal(status.type, 'STATUS');
assert.deepEqual(status.data, {temperature:27, humidity:65, light:0, raw:2100,
  alarm:'ON', fan:'ON', lock:'ON', state:'OPENED', curtain:100, mode:'MANUAL'});
assert.deepEqual(ack, {type:'ACK',command:'LOCK:CLOSE'});
assert.deepEqual(nack, {type:'NACK',command:'LOCK:OPEN',error:'ERR07'});
console.log('PASS: STM32 C frames -> React Native ProtocolParser.ts');
