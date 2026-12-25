// SPDX-FileCopyrightText: 2026 Suborno IME Authors
// SPDX-License-Identifier: GPL-3.0-or-later
// Frida TSF diagnostic trace -- CI E2E ONLY. Never shipped in the product,
// never injected by Suborno itself. Attached by frida_tsf_trace.py to the
// Notepad/WordPad test process to prove, inside the target PID/TID, whether
// SubornoIME.dll loads, which keyboard layout is active, and whether key
// messages reach ImmProcessKey / TranslateMessage.
'use strict';

function log(msg) {
  send({ type: 'log', tid: Process.getCurrentThreadId(), msg: msg });
}
function hex(v) {
  try { return '0x' + v.toString(16); } catch (e) { return String(v); }
}
function findExport(moduleName, name) {
  try {
    const m = Process.findModuleByName(moduleName);
    if (m !== null) {
      const a = m.findExportByName(name);
      if (a !== null) return a;
    }
  } catch (e) { /* fall through */ }
  try { return Module.findExportByName(moduleName, name); } catch (e) { return null; }
}
function hook(moduleName, name, callbacks) {
  const addr = findExport(moduleName, name);
  if (addr === null) { log('hook-missing ' + moduleName + '!' + name); return false; }
  try {
    Interceptor.attach(addr, callbacks);
    log('hook-ok ' + moduleName + '!' + name + ' @ ' + addr);
    return true;
  } catch (e) {
    log('hook-failed ' + moduleName + '!' + name + ': ' + e);
    return false;
  }
}

// Which relevant modules are already inside the target at attach time?
['SubornoIME.dll', 'msctf.dll', 'imm32.dll', 'msctfime.ime'].forEach(function (n) {
  const m = Process.findModuleByName(n);
  log('module ' + n + ' ' + (m === null ? 'ABSENT' : 'loaded @ ' + m.base));
  if (m !== null && n === 'SubornoIME.dll') {
    try {
      log('SubornoIME exports: ' +
        m.enumerateExports().map(function (e) { return e.name; }).join(','));
    } catch (e) { log('exports-enumerate-failed: ' + e); }
  }
});

// DLL load: proves the moment Suborno/msctf enter the target process.
hook('kernel32.dll', 'LoadLibraryExW', {
  onEnter: function (args) {
    try {
      const path = args[0].readUtf16String();
      if (/suborno|msctf|imm32/i.test(path)) { this.watch = path; log('LoadLibraryExW ' + path); }
    } catch (e) { /* ignore */ }
  },
  onLeave: function (retval) {
    if (this.watch) log('LoadLibraryExW done ' + this.watch + ' -> ' + retval);
  }
});

// Layout state inside the target thread.
hook('user32.dll', 'GetKeyboardLayout', {
  onLeave: function (retval) { log('GetKeyboardLayout -> HKL=' + hex(retval.toInt32() >>> 0)); }
});
hook('user32.dll', 'ActivateKeyboardLayout', {
  onEnter: function (args) { log('ActivateKeyboardLayout HKL=' + hex(args[0].toInt32() >>> 0) + ' flags=' + hex(args[1].toInt32())); },
  onLeave: function (retval) { log('ActivateKeyboardLayout -> prev HKL=' + hex(retval.toInt32() >>> 0)); }
});
hook('user32.dll', 'LoadKeyboardLayoutW', {
  onEnter: function (args) {
    try { log('LoadKeyboardLayoutW ' + args[0].readUtf16String() + ' flags=' + hex(args[1].toInt32())); } catch (e) { /* ignore */ }
  },
  onLeave: function (retval) { log('LoadKeyboardLayoutW -> HKL=' + hex(retval.toInt32() >>> 0)); }
});

// Key dispatch: ImmProcessKey return != 0 means an IME consumed the key.
function hookImm() {
  hook('imm32.dll', 'ImmProcessKey', {
    onEnter: function (args) {
      this.vk = args[1].toInt32();
      log('ImmProcessKey HKL=' + hex(args[0].toInt32() >>> 0) + ' vk=' + hex(this.vk));
    },
    onLeave: function (retval) { log('ImmProcessKey vk=' + hex(this.vk) + ' -> ' + retval.toInt32()); }
  });
  hook('imm32.dll', 'ImmSetOpenStatus', {
    onEnter: function (args) { log('ImmSetOpenStatus open=' + args[1].toInt32()); }
  });
}
if (Process.findModuleByName('imm32.dll') !== null) hookImm();

// TSF thread manager creation inside the target.
hook('msctf.dll', 'TF_CreateThreadMgr', {
  onLeave: function (retval) { log('TF_CreateThreadMgr -> hr=' + hex(retval.toInt32() >>> 0)); }
});

// Message flow: only key / language-change messages, to keep the log small.
// MSG (x64): hwnd@0, message@8, wParam@16, lParam@24.
const WATCH = { 0x0100: 'WM_KEYDOWN', 0x0101: 'WM_KEYUP', 0x0102: 'WM_CHAR',
                0x0050: 'WM_INPUTLANGCHANGEREQUEST', 0x0051: 'WM_INPUTLANGCHANGE',
                0x0281: 'WM_IME_SETCONTEXT', 0x0282: 'WM_IME_NOTIFY',
                0x0286: 'WM_IME_CHAR', 0x010F: 'WM_IME_KEYDOWN' };
function describeMsg(ptr) {
  try {
    const message = ptr.add(8).readU32();
    if (WATCH[message] === undefined) return null;
    return WATCH[message] + ' hwnd=' + ptr.readPointer() +
           ' wParam=' + hex(ptr.add(16).readPointer().toInt32() >>> 0) +
           ' lParam=' + hex(ptr.add(24).readPointer().toInt32() >>> 0);
  } catch (e) { return null; }
}
hook('user32.dll', 'TranslateMessage', {
  onEnter: function (args) { const d = describeMsg(args[0]); if (d) log('TranslateMessage ' + d); },
  onLeave: function (retval) { /* return logged via DispatchMessage pairing */ }
});
hook('user32.dll', 'DispatchMessageW', {
  onEnter: function (args) { const d = describeMsg(args[0]); if (d) log('DispatchMessageW ' + d); }
});
hook('user32.dll', 'PostMessageW', {
  onEnter: function (args) {
    const message = args[1].toInt32();
    if (WATCH[message] !== undefined) {
      log('PostMessageW ' + WATCH[message] + ' hwnd=' + args[0] +
          ' wParam=' + hex(args[2].toInt32() >>> 0));
    }
  }
});

log('FRIDA-READY pid=' + Process.id);
