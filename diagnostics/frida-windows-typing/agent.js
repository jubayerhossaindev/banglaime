// SPDX-License-Identifier: GPL-3.0-or-later
// Diagnostic only. Runs inside Notepad/WordPad on a CI runner via
// frida-server (localhost). Never shipped in the product.
'use strict';

function log(event, data) {
  send(Object.assign({
    event: event,
    pid: Process.id,
    tid: Process.getCurrentThreadId(),
    ts: Date.now()
  }, data || {}));
}

function hook(moduleName, exportName, callbacks) {
  try {
    const mod = Process.findModuleByName(moduleName);
    if (mod === null) { log('hook-skip-no-module', {module: moduleName, fn: exportName}); return; }
    const addr = mod.findExportByName(exportName);
    if (addr === null) { log('hook-skip-no-export', {module: moduleName, fn: exportName}); return; }
    Interceptor.attach(addr, callbacks);
    log('hook-ok', {module: moduleName, fn: exportName});
  } catch (e) {
    log('hook-error', {module: moduleName, fn: exportName, error: String(e)});
  }
}

log('agent-start', {arch: Process.arch, platform: Process.platform});
Process.enumerateModules().forEach(function (m) {
  if (/suborno|msctf|imm32|ctfmon/i.test(m.name)) log('module-present', {name: m.name, path: m.path});
});
try {
  Process.attachModuleObserver({
    onAdded: function (m) {
      if (/suborno|msctf|imm32|ctfmon/i.test(m.name)) log('module-loaded', {name: m.name, path: m.path});
    }
  });
} catch (e) { log('module-observer-error', {error: String(e)}); }

// Which keyboard layout does this thread think is active?
hook('user32.dll', 'GetKeyboardLayout', {
  onEnter: function (args) { this.tidArg = args[0].toInt32(); },
  onLeave: function (retval) { log('GetKeyboardLayout', {tidArg: this.tidArg, hkl: retval.toString()}); }
});
hook('user32.dll', 'ActivateKeyboardLayout', {
  onEnter: function (args) { log('ActivateKeyboardLayout-enter', {hkl: args[0].toString(), flags: args[1].toInt32()}); },
  onLeave: function (retval) { log('ActivateKeyboardLayout-leave', {hkl: retval.toString()}); }
});
hook('user32.dll', 'LoadKeyboardLayoutW', {
  onEnter: function (args) { log('LoadKeyboardLayoutW-enter', {klid: args[0].readUtf16String(), flags: args[1].toInt32()}); },
  onLeave: function (retval) { log('LoadKeyboardLayoutW-leave', {hkl: retval.toString()}); }
});
// WM_INPUTLANGCHANGEREQUEST = 0x0050, WM_INPUTLANGCHANGE = 0x0051
['PostMessageW', 'SendMessageW'].forEach(function (fn) {
  hook('user32.dll', fn, {
    onEnter: function (args) {
      const msg = args[1].toInt32();
      if (msg === 0x0050 || msg === 0x0051) {
        log(fn, {hwnd: args[0].toString(), msg: '0x' + msg.toString(16), wParam: args[2].toString(), lParamHkl: args[3].toString()});
      }
    }
  });
});
hook('user32.dll', 'GetForegroundWindow', {
  onLeave: function (retval) { log('GetForegroundWindow', {hwnd: retval.toString()}); }
});
// Legacy IMM path: return 0 = key not processed by IME.
hook('imm32.dll', 'ImmProcessKey', {
  onEnter: function (args) { log('ImmProcessKey-enter', {hwnd: args[0].toString(), vk: args[2].toInt32()}); },
  onLeave: function (retval) { log('ImmProcessKey-leave', {result: retval.toInt32()}); }
});
hook('kernel32.dll', 'LoadLibraryExW', {
  onEnter: function (args) {
    try {
      const name = args[0].readUtf16String();
      if (name && /suborno|msctf|imm/i.test(name)) log('LoadLibraryExW', {name: name});
    } catch (e) { /* ignore */ }
  }
});
log('agent-ready', {});
