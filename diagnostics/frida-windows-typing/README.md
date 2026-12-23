# Frida Windows Bangla-typing diagnostic

Separate branch `diag/frida-windows-bangla-typing` only. Not part of the
product, not merged into main or PR #57.

CI (`.github/workflows/frida-windows-typing-diag.yml`) runs only on this
branch: builds Suborno, starts `frida-server` on `127.0.0.1:27042` with a
CI-only token, connects with the Python client, spawns Notepad and WordPad
under Frida, types `ami `, and uploads JSON-line logs as an artifact.

Agent hooks: module load (Suborno/msctf/imm32), `GetKeyboardLayout`,
`ActivateKeyboardLayout`, `LoadKeyboardLayoutW`,
`WM_INPUTLANGCHANGEREQUEST`/`WM_INPUTLANGCHANGE`, `ImmProcessKey`.
Server is always stopped at the end of the run.
