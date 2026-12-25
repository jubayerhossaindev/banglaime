<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
# Installer custom UI — proof, design choice, remaining differences

Reference: six screens (welcome, features, installing 72%, update,
finished amar→আমার, uninstall) plus same-style update notification.
Goal: 100% same-to-same look without breaking installer safety
(no upgrade block, no restart, no closing apps, rename-then-delete,
settings/learned words kept, uninstall restore, correct-UAC user).

## Options considered (evidence first)

| Option | Verdict | Why |
|---|---|---|
| A. Full custom native installer replacing Inno | **Rejected** | Must reimplement file copy, registry, uninstall registration, upgrade rename-then-delete, rollback, pending-rename queue, original-user provisioning. Every safety property above would be new unproven code. |
| B. Custom native front-end driving Inno silently (`/VERYSILENT`) | **Rejected** | Silent Inno gives an external process no progress callback and no cancel confirmation; killing it mid-install loses rollback and can leave a half-registered TSF profile. Double UAC risk (front-end + Setup). Error dialogs become invisible. The reference installing screen (live %, checklist) cannot be truthful this way. |
| C. Inno engine + custom-drawn controls inside the wizard (chosen) | **Chosen** | Page flow, cancel confirmation, silent mode, upgrade/uninstall logic stay Inno's own proven paths. Drawing uses only documented Pascal Script classes (`TPanel`, `TLabel`, `TNewCheckBox`, `CreateCustomPage`) plus Win32 window regions (`CreateRoundRectRgn`) and documented progress-bar messages (`PBM_SETBARCOLOR`/`PBM_SETBKCOLOR`). Pill buttons forward clicks to Inno's hidden standard buttons. |

## Proven Inno limits (official docs / changelog)

- `TNewStaticText` has `Color` but **no `Transparent`** property
  (Support Classes Reference). Using it broke CI run 51782225861
  (`Unknown identifier 'TRANSPARENT'`, line 392). Fixed by setting
  label `Color` to the parent background; a contract test now
  forbids `.Transparent` in the script.
- `TNewStaticText.Alignment` was only added in **Inno Setup 6.7.1**
  (2026-02-17, official revision history). CI caches its Inno
  install, so the script must not depend on it: centred labels use
  `TLabel`, whose `Alignment` is documented in every Inno 6.
- No custom window chrome, no card shadow property, no animation
  timer inside Setup: shadows are offset grey panels, the installing
  spinner cycles on `CurInstallProgressChanged` callbacks, and the
  standard Windows title bar remains.
- Wizard images are fixed-size bitmaps (164×314 / 55×55, 2x variants);
  the welcome hero is that banner plus drawn pill/labels, not a
  full-bleed photographic hero.

## What now matches the reference

1. Welcome: red-green banner, স logo, slogan, version pill
   (সংস্করণ • Windows 10/11), বাতিল করুন / শুরু করুন pill buttons.
2. Features: three white rounded cards with soft shadow and coloured
   icon circles (⌨ সহজ টাইপিং, ✨ স্মার্ট সাজেশন, ▣ সব অ্যাপে চলে),
   হালকা ও দ্রুত footer, desktop-icon checkbox (replaces the old
   English additional-tasks page).
3. Installing: স logo circle, centred ইনস্টল হচ্ছে… title, rounded
   green progress gauge, percent row (ইনস্টল হচ্ছে • N% / ফাইল কপি
   হচ্ছে…), checklist card with spinner→✓ steps.
4. Update: স logo, আপডেটেড card (same-version text when already
   latest), পুনরায় চালু করার প্রয়োজন নেই card.
5. Finished: green ✓ circle, amar → আমার card, বাংলা লেখা শুরু করুন
   pill; post-install checkboxes remain below the card.
6. Uninstall: স logo, সুবর্ণ মুছে ফেলবেন?, trash icon circle,
   delete-all checkbox **unchecked by default**, ♥ reinstall line,
   pill বাতিল করুন / আনইনস্টল করুন; cancel removes nothing.
7. No Ready page and no additional-tasks page (reference flow).
   License page labels/radios are Bangla; the GPL legal text itself
   stays English (it is the licence, not UI copy).

## Remaining differences (honest list, not 100%)

- Standard Windows title bar and Inno header band remain; reference
  shows a borderless-feeling window with centred titles only.
- Welcome hero is the fixed wizard bitmap (স logo, slogan, Bangla
  keyboard rows, falling letters), not full-bleed; the reference
  flower is baked into both banner scales on the right side
  (`scripts/draw_installer_flower.py`, deterministic/idempotent).
  Two falling letters still overlap the সুবর্ণ wordmark. No
  falling-letter animation inside Setup.
- Inno `TColor` literals are `$BBGGRR`, not CSS `#RRGGBB` (official
  Inno docs: color values are `$bbggrr`): brand green `#006A4E` is
  `$4E6A00`, brand red `#C62828` is `$2828C6`, pale pink `#FBE3E3`
  is `$E3E3FB`, and every other asymmetric palette literal was
  converted the same way. The CSS-order literals rendered olive
  headings, a blue sparkle icon and a blue-tinted pink card; fixed
  and pinned by the contract test, which now forbids every
  CSS-order palette literal.
- Colored panels need `ParentBackground := False`: without it Inno
  themes make `TPanel` transparent and its `Color` never shows (CI
  screenshot 51793496362: the green Next pill rendered white with
  white text). Pill order follows the reference: Cancel left,
  Back middle, Next/Start rightmost.
- Card shadows are flat offset panels, not blurred shadows.
- Icon glyphs (⌨ ✨ ▣ 🗑) depend on Segoe UI Symbol on the target PC;
  CI screenshots are the evidence, a real-PC look is still required.
- Pill buttons are mouse targets forwarding to hidden Inno buttons;
  they are not separate keyboard-focusable/accessible controls.
- Installing screen cannot show the reference's centred disabled
  cancel pill; Inno's cancel stays in the button row (cancel during
  install must keep Inno's confirmation semantics).
- Confetti on the finished screen is drawn as static rounded
  panels around the check circle (brand red/green, yellow, pink,
  teal, orange); it does not fall/animate -- Inno has no animation
  timer inside Setup and none is faked with threads.

## Evidence gates

- `reference_ui_contract` CTest: needles above + `.Transparent`
  forbidden + `CloseApplications=no` / `AlwaysRestart=no` pinned.
- CI screenshot step captures welcome, features and license pages as
  artifacts (Setup closed without installing).
- Locked-DLL upgrade leg (`test_installer_upgrade_locked_dll.ps1`)
  and the full desktop E2E workflow must pass on the exact head;
  branch pushes do not trigger the main E2E workflow (push triggers
  are main/master + PR + manual dispatch), so it is run explicitly
  with `workflow_dispatch` on the exact head.
