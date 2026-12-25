// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Suborno native installer window (Win32 + Direct2D + DirectWrite).
//
// Why this exists: the reference installer design (hero flowers and
// keyboard, feature cards, pill progress with a tick checklist,
// amar -> আমার finish, confetti) cannot be drawn with Inno Setup's
// stock VCL wizard controls; the PC video of 2026-12-25 proved the
// themed wizard still looked like a default installer. This window
// draws the six reference screens itself and drives the proven Inno
// engine silently, so the upgrade safety contract stays exactly
// where it was proven: rename-then-delete of the mapped TSF DLL, no
// application closing, no block, no restart (AlwaysRestart=no in
// installer/windows/suborno_installer.iss, locked-DLL upgrade E2E).
//
// Modes:
//   (default)            install flow: welcome -> features ->
//                        installing -> update -> done
//   --uninstall          uninstall screen, drives unins000.exe
//   --engine=<path>      Inno engine exe (default: sibling
//                        Suborno-Setup-engine.exe)
//   --screen=<name>      open on one screen (visual regression)
//   --screenshot=<path>  render that screen to PNG and exit

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <d2d1.h>
#include <dwrite.h>
#include <shellapi.h>
#include <wincodec.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr float kWidth = 880.0F;
constexpr float kHeight = 620.0F;
constexpr wchar_t kVersion[] = L"১.০.৮";
constexpr UINT kMsgProgress = WM_APP + 1;
constexpr UINT kMsgFinished = WM_APP + 2;

enum class Screen { Welcome, Features, Installing, Update, Done, Uninstall };

struct Color {
  float r;
  float g;
  float b;
  float a = 1.0F;
  [[nodiscard]] D2D1_COLOR_F d2d() const {
    return {r, g, b, a};
  }
};

constexpr Color rgb(std::uint32_t hex, float alpha = 1.0F) {
  return {static_cast<float>((hex >> 16U) & 0xFFU) / 255.0F,
          static_cast<float>((hex >> 8U) & 0xFFU) / 255.0F,
          static_cast<float>(hex & 0xFFU) / 255.0F, alpha};
}

constexpr Color kGreen = rgb(0x0B7A43);
constexpr Color kGreenBright = rgb(0x16A34A);
constexpr Color kGreenSoft = rgb(0xE7F6EC);
constexpr Color kRed = rgb(0xC62828);
constexpr Color kPink = rgb(0xF8BBD0);
constexpr Color kInk = rgb(0x1F2937);
constexpr Color kMuted = rgb(0x5B6B5E);
constexpr Color kCard = rgb(0xFFFFFF);
constexpr Color kBorder = rgb(0xD7E8DC);
constexpr Color kTrack = rgb(0xE3EDE5);

template <typename T> struct ComPtr {
  T *ptr = nullptr;
  ComPtr() = default;
  ComPtr(const ComPtr &) = delete;
  ComPtr &operator=(const ComPtr &) = delete;
  ComPtr(ComPtr &&other) noexcept : ptr(std::exchange(other.ptr, nullptr)) {}
  ComPtr &operator=(ComPtr &&other) noexcept {
    if (this != &other) {
      reset();
      ptr = std::exchange(other.ptr, nullptr);
    }
    return *this;
  }
  ~ComPtr() {
    reset();
  }
  void reset() {
    if (ptr != nullptr) {
      ptr->Release();
      ptr = nullptr;
    }
  }
  T *get() const {
    return ptr;
  }
  T *operator->() const {
    return ptr;
  }
  T **put() {
    reset();
    return &ptr;
  }
  explicit operator bool() const {
    return ptr != nullptr;
  }
};

struct Button {
  D2D1_RECT_F rect{};
  std::wstring label;
  int id = 0;
  bool primary = false;
  bool enabled = true;
};

struct App {
  HWND hwnd = nullptr;
  Screen screen = Screen::Welcome;
  bool uninstallMode = false;
  bool deleteData = false;
  bool installing = false;
  bool failed = false;
  int progress = 0; // 0..100, from the engine log, never fake-complete
  std::wstring enginePath;
  std::wstring statusLine;
  std::vector<Button> buttons;
  int hoverId = -1;
  int focusId = -1;
  ComPtr<ID2D1Factory> d2d;
  ComPtr<IDWriteFactory> dwrite;
  ComPtr<ID2D1HwndRenderTarget> target;
};

App g_app;

std::wstring exeDirectory() {
  std::array<wchar_t, MAX_PATH> buffer{};
  const DWORD length =
      GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
  std::wstring path(buffer.data(), length);
  const std::size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? std::wstring{} : path.substr(0, slash + 1);
}

std::wstring installedDirectory() {
  // Inno records InstallLocation under its uninstall key.
  const wchar_t *key = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\"
                       L"{7A9E4B21-6C3D-4F8A-9B12-5D4E8F2C1A09}_is1";
  std::array<wchar_t, MAX_PATH> buffer{};
  DWORD bytes = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
  if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"InstallLocation", RRF_RT_REG_SZ, nullptr,
                   buffer.data(), &bytes) == ERROR_SUCCESS) {
    return buffer.data();
  }
  return {};
}

// ---------------------------------------------------------------- text
ComPtr<IDWriteTextFormat> makeFormat(App &app, float size, bool bold) {
  ComPtr<IDWriteTextFormat> format;
  // Nirmala UI ships with Windows and shapes Bengali conjuncts
  // correctly through DirectWrite; the system font fallback covers
  // any glyph it lacks. This is the fix for the garbled Welcome
  // heading the GDI path produced on the user's PC.
  app.dwrite->CreateTextFormat(
      L"Nirmala UI", nullptr, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
      DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"bn-BD", format.put());
  return format;
}

void drawText(App &app, ID2D1RenderTarget *rt, const std::wstring &text, D2D1_RECT_F rect,
              float size, Color color, bool bold = false,
              DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
  ComPtr<IDWriteTextFormat> format = makeFormat(app, size, bold);
  if (!format) {
    return;
  }
  format->SetTextAlignment(align);
  format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
  ComPtr<ID2D1SolidColorBrush> brush;
  rt->CreateSolidColorBrush(color.d2d(), brush.put());
  if (brush) {
    rt->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), format.get(), rect, brush.get());
  }
}

void fillRounded(ID2D1RenderTarget *rt, D2D1_RECT_F rect, float radius, Color color) {
  ComPtr<ID2D1SolidColorBrush> brush;
  rt->CreateSolidColorBrush(color.d2d(), brush.put());
  if (brush) {
    rt->FillRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush.get());
  }
}

void strokeRounded(ID2D1RenderTarget *rt, D2D1_RECT_F rect, float radius, Color color,
                   float width = 1.0F) {
  ComPtr<ID2D1SolidColorBrush> brush;
  rt->CreateSolidColorBrush(color.d2d(), brush.put());
  if (brush) {
    rt->DrawRoundedRectangle(D2D1::RoundedRect(rect, radius, radius), brush.get(), width);
  }
}

void fillEllipse(ID2D1RenderTarget *rt, float cx, float cy, float rx, float ry, Color color) {
  ComPtr<ID2D1SolidColorBrush> brush;
  rt->CreateSolidColorBrush(color.d2d(), brush.put());
  if (brush) {
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), rx, ry), brush.get());
  }
}

// The স logo: red/green split disc, white dental স. Same mark on
// every surface (installer, tray, Top Bar, Settings, Welcome).
void drawLogo(App &app, ID2D1RenderTarget *rt, float cx, float cy, float radius) {
  ComPtr<ID2D1SolidColorBrush> green;
  ComPtr<ID2D1SolidColorBrush> red;
  rt->CreateSolidColorBrush(kGreen.d2d(), green.put());
  rt->CreateSolidColorBrush(kRed.d2d(), red.put());
  if (!green || !red) {
    return;
  }
  ComPtr<ID2D1PathGeometry> left;
  ComPtr<ID2D1PathGeometry> right;
  app.d2d->CreatePathGeometry(left.put());
  app.d2d->CreatePathGeometry(right.put());
  if (!left || !right) {
    return;
  }
  for (int half = 0; half < 2; ++half) {
    ComPtr<ID2D1GeometrySink> sink;
    (half == 0 ? left : right)->Open(sink.put());
    if (!sink) {
      return;
    }
    const float sweep = half == 0 ? -1.0F : 1.0F;
    sink->BeginFigure(D2D1::Point2F(cx, cy - radius), D2D1_FIGURE_BEGIN_FILLED);
    sink->AddArc(D2D1::ArcSegment(D2D1::Point2F(cx, cy + radius), D2D1::SizeF(radius, radius), 0.0F,
                                  sweep < 0 ? D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE
                                            : D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                  D2D1_ARC_SIZE_SMALL));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
  }
  rt->FillGeometry(left.get(), green.get());
  rt->FillGeometry(right.get(), red.get());
  drawText(app, rt, L"স", D2D1::RectF(cx - radius, cy - radius * 0.78F, cx + radius, cy + radius),
           radius * 1.25F, rgb(0xFFFFFF), true, DWRITE_TEXT_ALIGNMENT_CENTER);
}

void drawFlowers(ID2D1RenderTarget *rt, float cx, float cy, float scale) {
  // Soft lily petals, reference hero right side.
  const std::array<std::array<float, 4>, 6> petals = {{{0, -46, 20, 52},
                                                       {-40, -28, 18, 46},
                                                       {40, -28, 18, 46},
                                                       {-52, 6, 16, 40},
                                                       {52, 6, 16, 40},
                                                       {0, 22, 18, 42}}};
  for (const auto &petal : petals) {
    fillEllipse(rt, cx + petal[0] * scale, cy + petal[1] * scale, petal[2] * scale,
                petal[3] * scale, rgb(0xFFFFFF, 0.92F));
  }
  fillEllipse(rt, cx, cy - 6 * scale, 26 * scale, 20 * scale, rgb(0xFCE4EC, 0.95F));
  fillEllipse(rt, cx, cy, 9 * scale, 9 * scale, rgb(0xF9A8C9));
  // Pink accent flower above.
  for (int i = 0; i < 5; ++i) {
    const float angle = static_cast<float>(i) * 1.2566F;
    fillEllipse(rt, cx + 78 * scale + std::cos(angle) * 20 * scale,
                cy - 96 * scale + std::sin(angle) * 20 * scale, 17 * scale, 17 * scale,
                rgb(0xF48FB1, 0.9F));
  }
  fillEllipse(rt, cx + 78 * scale, cy - 96 * scale, 10 * scale, 10 * scale, rgb(0xFCE4EC));
  // Leaves.
  fillEllipse(rt, cx - 84 * scale, cy + 40 * scale, 44 * scale, 14 * scale, rgb(0xA5D6A7, 0.8F));
  fillEllipse(rt, cx + 88 * scale, cy + 52 * scale, 48 * scale, 15 * scale, rgb(0x81C784, 0.75F));
}

void drawKeyboardBackdrop(App &app, ID2D1RenderTarget *rt, float x, float y, float scale,
                          float alpha) {
  const std::array<std::array<const wchar_t *, 6>, 3> rows = {
      {{L"অ", L"আ", L"ই", L"ঈ", L"উ", L"ঊ"},
       {L"ক", L"খ", L"গ", L"ঘ", L"ঙ", L"চ"},
       {L"a", L"m", L"a", L"r", L"আমার", L""}}};
  for (std::size_t row = 0; row < rows.size(); ++row) {
    for (std::size_t col = 0; col < rows[row].size(); ++col) {
      if (rows[row][col][0] == L'\0') {
        continue;
      }
      const float keyW = (col == 4 && row == 2 ? 92.0F : 58.0F) * scale;
      const float kx =
          x + static_cast<float>(col) * 66.0F * scale + static_cast<float>(row) * 18.0F * scale;
      const float ky = y + static_cast<float>(row) * 58.0F * scale;
      const bool accent = row == 2 && col == 4;
      fillRounded(rt, D2D1::RectF(kx, ky, kx + keyW, ky + 48.0F * scale), 9.0F * scale,
                  accent ? rgb(0x16A34A, alpha) : rgb(0xFFFFFF, alpha * 0.85F));
      strokeRounded(rt, D2D1::RectF(kx, ky, kx + keyW, ky + 48.0F * scale), 9.0F * scale,
                    rgb(0xCBD5C0, alpha));
      drawText(app, rt, rows[row][col],
               D2D1::RectF(kx, ky + 9.0F * scale, kx + keyW, ky + 48.0F * scale), 22.0F * scale,
               accent ? rgb(0xFFFFFF) : rgb(0x6B7B6E, alpha), accent, DWRITE_TEXT_ALIGNMENT_CENTER);
    }
  }
}

void drawBackground(ID2D1RenderTarget *rt) {
  rt->Clear(rgb(0xF7FBF7).d2d());
  // Soft green/pink wash, top-right like the reference hero.
  fillEllipse(rt, kWidth - 60, 30, 420, 240, rgb(0xFCE7F1, 0.55F));
  fillEllipse(rt, kWidth - 190, 150, 330, 210, rgb(0xDCF2E3, 0.65F));
  fillEllipse(rt, 40, kHeight - 30, 300, 170, rgb(0xE4F4E8, 0.6F));
}

void drawTitleBar(App &app, ID2D1RenderTarget *rt) {
  drawLogo(app, rt, 34, 30, 15);
  drawText(app, rt, L"সুবর্ণ সেটআপ", D2D1::RectF(58, 17, 260, 46), 17, kInk, true);
  drawText(app, rt, L"—  □  ✕", D2D1::RectF(kWidth - 130, 15, kWidth - 24, 46), 17, kMuted, false,
           DWRITE_TEXT_ALIGNMENT_TRAILING);
}

void addButton(App &app, D2D1_RECT_F rect, std::wstring label, int id, bool primary,
               bool enabled = true) {
  app.buttons.push_back({rect, std::move(label), id, primary, enabled});
}

void drawButtons(App &app, ID2D1RenderTarget *rt) {
  for (const Button &button : app.buttons) {
    const float radius = (button.rect.bottom - button.rect.top) / 2.0F;
    Color fill = button.primary ? kGreenBright : rgb(0xFFFFFF);
    if (!button.enabled) {
      fill = rgb(0xE5E7EB);
    } else if (app.hoverId == button.id && button.primary) {
      fill = kGreen;
    }
    fillRounded(rt, button.rect, radius, fill);
    if (!button.primary) {
      strokeRounded(rt, button.rect, radius, kBorder);
    }
    if (app.focusId == button.id) {
      strokeRounded(rt,
                    D2D1::RectF(button.rect.left - 3, button.rect.top - 3, button.rect.right + 3,
                                button.rect.bottom + 3),
                    radius + 3, kGreen, 2.0F);
    }
    drawText(
        app, rt, button.label,
        D2D1::RectF(button.rect.left, button.rect.top + 11, button.rect.right, button.rect.bottom),
        19, button.primary && button.enabled ? rgb(0xFFFFFF) : kInk, true,
        DWRITE_TEXT_ALIGNMENT_CENTER);
  }
}

void drawCheck(App &app, ID2D1RenderTarget *rt, float cx, float cy, float radius, bool done) {
  fillEllipse(rt, cx, cy, radius, radius, done ? kGreenBright : rgb(0xFFFFFF));
  if (!done) {
    strokeRounded(rt, D2D1::RectF(cx - radius, cy - radius, cx + radius, cy + radius), radius,
                  rgb(0x9DB8A4), 2.0F);
    return;
  }
  drawText(app, rt, L"✓", D2D1::RectF(cx - radius, cy - radius * 0.85F, cx + radius, cy + radius),
           radius * 1.3F, rgb(0xFFFFFF), true, DWRITE_TEXT_ALIGNMENT_CENTER);
}

void drawWelcome(App &app, ID2D1RenderTarget *rt) {
  drawKeyboardBackdrop(app, rt, 470, 360, 0.92F, 0.55F);
  drawFlowers(rt, 716, 226, 1.05F);
  drawLogo(app, rt, 128, 196, 66);
  drawText(app, rt, L"সুবর্ণ", D2D1::RectF(216, 118, 560, 196), 64, kGreen, true);
  drawText(app, rt, L"বাংলা কীবোর্ড", D2D1::RectF(220, 192, 560, 238), 32, kInk, true);
  drawText(app, rt, L"ভাষা আমার অধিকার", D2D1::RectF(220, 244, 560, 282), 25, kInk, true);
  drawText(app, rt, L"লেখা আমার শক্তি", D2D1::RectF(220, 278, 560, 316), 25, kRed, true);
  drawText(app, rt,
           L"সুবর্ণ বাংলা কীবোর্ড ইনস্টল করতে স্বাগতম।\n"
           L"সহজে, দ্রুত ও নির্ভুলভাবে বাংলায় লিখুন —\n"
           L"যেকোনো অ্যাপে, যেকোনো সময়।",
           D2D1::RectF(64, 330, 520, 440), 20, kMuted);
  const D2D1_RECT_F pill = D2D1::RectF(64, 452, 392, 496);
  fillRounded(rt, pill, 22, kGreenSoft);
  drawText(app, rt, std::wstring{L"✓  সংস্করণ "} + kVersion + L"  •  Windows 10 / 11",
           D2D1::RectF(pill.left + 18, pill.top + 9, pill.right, pill.bottom), 18, kGreen, true);
  addButton(app, D2D1::RectF(64, 528, 240, 580), L"বাতিল করুন", 1, false);
  addButton(app, D2D1::RectF(600, 528, 816, 580), L"শুরু করুন  →", 2, true);
}

void drawFeatures(App &app, ID2D1RenderTarget *rt) {
  drawLogo(app, rt, kWidth / 2, 104, 30);
  drawText(app, rt, L"কেন সুবর্ণ বেছে নেবেন?", D2D1::RectF(140, 148, kWidth - 140, 204), 36, kInk,
           true, DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"বাংলা লেখাকে করুন আরও সহজ ও আনন্দের।", D2D1::RectF(140, 202, kWidth - 140, 238),
           20, kMuted, false, DWRITE_TEXT_ALIGNMENT_CENTER);
  struct Card {
    const wchar_t *icon;
    Color tint;
    const wchar_t *title;
    const wchar_t *body;
  };
  const std::array<Card, 3> cards = {
      {{L"⌨", rgb(0xDCF2E3), L"সহজ টাইপিং", L"ইংরেজি অক্ষরে লিখলেই\nবাংলা শব্দ সঙ্গে সঙ্গে।"},
       {L"✦", rgb(0xFCE4EC), L"স্মার্ট সাজেশন", L"সঠিক শব্দের সুন্দর\nসাজেশন ও\nঅটো-কারেকশন।"},
       {L"▣", rgb(0xDCF2E3), L"সব অ্যাপে চলে",
        L"Word, Browser,\nFacebook, সব\nজায়গায় ব্যবহারযোগ্য।"}}};
  for (std::size_t i = 0; i < cards.size(); ++i) {
    const float x = 84.0F + static_cast<float>(i) * 248.0F;
    const D2D1_RECT_F card = D2D1::RectF(x, 262, x + 224, 468);
    fillRounded(rt, card, 18, kCard);
    strokeRounded(rt, card, 18, kBorder);
    fillEllipse(rt, x + 112, 322, 40, 40, cards[i].tint);
    drawText(app, rt, cards[i].icon, D2D1::RectF(x + 62, 292, x + 162, 356), 40, kGreen, true,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    drawText(app, rt, cards[i].title, D2D1::RectF(x + 12, 376, x + 212, 412), 23, kInk, true,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    drawText(app, rt, cards[i].body, D2D1::RectF(x + 12, 412, x + 212, 468), 17, kMuted, false,
             DWRITE_TEXT_ALIGNMENT_CENTER);
  }
  drawText(app, rt,
           L"✓  হালকা ও দ্রুত      •      ✓  ইন্টারনেট ছাড়াই চলে      •      "
           L"সম্পূর্ণ ফ্রি",
           D2D1::RectF(84, 486, kWidth - 84, 520), 18, kGreen, true, DWRITE_TEXT_ALIGNMENT_CENTER);
  addButton(app, D2D1::RectF(64, 528, 252, 580), L"←  পূর্ববর্তী", 3, false);
  addButton(app, D2D1::RectF(612, 528, 816, 580), L"পরবর্তী  →", 4, true);
}

void drawInstalling(App &app, ID2D1RenderTarget *rt) {
  drawLogo(app, rt, kWidth / 2, 108, 32);
  drawText(app, rt, app.failed ? L"ইনস্টল শেষ হয়নি" : L"ইনস্টল হচ্ছে...",
           D2D1::RectF(140, 156, kWidth - 140, 210), 38, kInk, true, DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt,
           app.failed ? L"চিন্তা নেই — আগের সংস্করণ ঠিক আছে। আবার চেষ্টা করুন।"
                      : L"অনুগ্রহ করে একটু অপেক্ষা করুন।",
           D2D1::RectF(140, 208, kWidth - 140, 244), 20, kMuted, false,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  const D2D1_RECT_F track = D2D1::RectF(84, 272, kWidth - 84, 302);
  fillRounded(rt, track, 15, kTrack);
  const float filled =
      (track.right - track.left) * static_cast<float>(std::clamp(app.progress, 0, 100)) / 100.0F;
  if (filled > 30.0F) {
    fillRounded(rt, D2D1::RectF(track.left, track.top, track.left + filled, track.bottom), 15,
                kGreenBright);
  }
  drawText(app, rt, L"ইনস্টল হচ্ছে  •  " + std::to_wstring(app.progress) + L"%",
           D2D1::RectF(84, 312, 420, 344), 18, kInk, true);
  drawText(app, rt, app.statusLine.empty() ? L"ফাইল কপি হচ্ছে..." : app.statusLine,
           D2D1::RectF(460, 312, kWidth - 84, 344), 17, kMuted, false,
           DWRITE_TEXT_ALIGNMENT_TRAILING);
  const D2D1_RECT_F panel = D2D1::RectF(84, 360, kWidth - 84, 492);
  fillRounded(rt, panel, 16, kGreenSoft);
  strokeRounded(rt, panel, 16, kBorder);
  const std::array<const wchar_t *, 3> steps = {L"প্রোগ্রাম ফাইল কপি হচ্ছে", L"বাংলা অভিধান যোগ হচ্ছে",
                                                L"কীবোর্ড সেটআপ হচ্ছে..."};
  for (std::size_t i = 0; i < steps.size(); ++i) {
    const float y = 386.0F + static_cast<float>(i) * 40.0F;
    const bool done = app.progress >= static_cast<int>((i + 1) * 33);
    drawCheck(app, rt, 124, y + 12, 13, done);
    drawText(app, rt, steps[i], D2D1::RectF(152, y, kWidth - 120, y + 32), 19, kInk);
  }
  const D2D1_RECT_F pill = D2D1::RectF(318, 508, 562, 546);
  fillRounded(rt, pill, 19, rgb(0xFFFFFF));
  strokeRounded(rt, pill, 19, kBorder);
  drawText(app, rt, L"◷  কয়েক মুহূর্ত লাগতে পারে",
           D2D1::RectF(pill.left, pill.top + 6, pill.right, pill.bottom), 17, kMuted, false,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  if (app.failed) {
    addButton(app, D2D1::RectF(612, 556, 816, 604), L"আবার চেষ্টা করুন", 4, true);
  }
}

void drawUpdate(App &app, ID2D1RenderTarget *rt) {
  drawLogo(app, rt, kWidth / 2, 104, 30);
  drawText(app, rt, L"আপনার সুবর্ণ হালনাগাদ আছে", D2D1::RectF(90, 150, kWidth - 90, 206), 37, kInk,
           true, DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"আপনি সর্বশেষ সংস্করণ ব্যবহার করছেন।\nনতুন কোনো আপডেট নেই।",
           D2D1::RectF(190, 208, kWidth - 190, 272), 20, kMuted, false,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  const D2D1_RECT_F card = D2D1::RectF(120, 292, kWidth - 120, 392);
  fillRounded(rt, card, 18, kCard);
  strokeRounded(rt, card, 18, kBorder);
  drawCheck(app, rt, 178, 342, 27, true);
  drawText(app, rt, L"সুবর্ণ বাংলা কীবোর্ড", D2D1::RectF(224, 312, 560, 348), 24, kInk, true);
  drawText(app, rt, std::wstring{L"সংস্করণ "} + kVersion + L" (সর্বশেষ)",
           D2D1::RectF(224, 348, 560, 380), 18, kMuted);
  const D2D1_RECT_F badge = D2D1::RectF(592, 322, 732, 362);
  fillRounded(rt, badge, 12, kGreenSoft);
  drawText(app, rt, L"✓ আপডেটেড", D2D1::RectF(badge.left, badge.top + 7, badge.right, badge.bottom),
           18, kGreen, true, DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"↻", D2D1::RectF(140, 418, 200, 478), 42, kGreen, true,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"পুনরায় চালু করার প্রয়োজন নেই", D2D1::RectF(216, 420, kWidth - 120, 456), 23,
           kInk, true);
  drawText(app, rt, L"আপনি এখনই লিখতে পারেন, আপনার কাজে\nকোনো ব্যাঘাত হবে না।",
           D2D1::RectF(216, 456, kWidth - 120, 512), 19, kMuted);
  addButton(app, D2D1::RectF(64, 528, 252, 580), L"পূর্ববর্তী", 3, false);
  addButton(app, D2D1::RectF(612, 528, 816, 580), L"পরবর্তী  →", 5, true);
}

void drawDone(App &app, ID2D1RenderTarget *rt) {
  // Confetti, reference finish screen.
  const std::array<Color, 4> confetti = {kGreenBright, kPink, rgb(0xA5D6A7), rgb(0xF48FB1)};
  for (int i = 0; i < 46; ++i) {
    const float x = 70.0F + static_cast<float>((i * 173) % 740);
    const float y = 70.0F + static_cast<float>((i * 97) % 300);
    fillEllipse(rt, x, y, 5, 9, confetti[static_cast<std::size_t>(i) % confetti.size()]);
  }
  drawCheck(app, rt, kWidth / 2, 128, 36, true);
  drawText(app, rt, L"ইনস্টল সম্পন্ন হয়েছে!", D2D1::RectF(140, 182, kWidth - 140, 238), 40, kInk, true,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"সুবর্ণ বাংলা কীবোর্ড এখন প্রস্তুত।", D2D1::RectF(140, 238, kWidth - 140, 272), 20,
           kMuted, false, DWRITE_TEXT_ALIGNMENT_CENTER);
  const D2D1_RECT_F card = D2D1::RectF(120, 292, kWidth - 120, 486);
  fillRounded(rt, card, 18, kCard);
  strokeRounded(rt, card, 18, kBorder);
  drawText(app, rt, L"টাইপ করুন:", D2D1::RectF(152, 312, 360, 344), 19, kInk, true);
  const D2D1_RECT_F input = D2D1::RectF(152, 352, 398, 414);
  fillRounded(rt, input, 12, rgb(0xFFFFFF));
  strokeRounded(rt, input, 12, kBorder);
  drawText(app, rt, L"amar",
           D2D1::RectF(input.left + 20, input.top + 14, input.right, input.bottom), 26, kInk);
  drawText(app, rt, L"→", D2D1::RectF(408, 362, 462, 410), 34, kMuted, true,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  const D2D1_RECT_F output = D2D1::RectF(472, 344, 728, 422);
  fillRounded(rt, output, 14, kGreenSoft);
  strokeRounded(rt, output, 14, kGreenBright, 2.0F);
  drawText(app, rt, L"আমার",
           D2D1::RectF(output.left, output.top + 8, output.right - 44, output.bottom), 44, kGreen,
           true, DWRITE_TEXT_ALIGNMENT_CENTER);
  drawCheck(app, rt, 700, 398, 14, true);
  drawText(app, rt, L"ইংরেজিতে লিখুন, বাংলায় পান\n— এত সহজ!", D2D1::RectF(152, 428, 430, 486), 19,
           kMuted);
  drawKeyboardBackdrop(app, rt, 478, 430, 0.42F, 0.9F);
  addButton(app, D2D1::RectF(64, 528, 252, 580), L"পূর্ববর্তী", 6, false);
  addButton(app, D2D1::RectF(540, 528, 816, 580), L"বাংলা লেখা শুরু করুন  →", 7, true);
}

void drawUninstall(App &app, ID2D1RenderTarget *rt) {
  drawKeyboardBackdrop(app, rt, 500, 300, 0.8F, 0.35F);
  drawLogo(app, rt, kWidth / 2, 104, 30);
  drawText(app, rt, L"সুবর্ণ মুছে ফেলবেন?", D2D1::RectF(140, 150, kWidth - 140, 206), 38, kInk, true,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"সুবর্ণ বাংলা কীবোর্ড আনইনস্টল করা হবে।\nআপনার লেখা বন্ধ হয়ে যাবে।",
           D2D1::RectF(190, 208, kWidth - 190, 272), 20, kMuted, false,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"🗑", D2D1::RectF(kWidth / 2 - 40, 282, kWidth / 2 + 40, 356), 58, kGreen,
           false, DWRITE_TEXT_ALIGNMENT_CENTER);
  const D2D1_RECT_F card = D2D1::RectF(120, 376, kWidth - 120, 506);
  fillRounded(rt, card, 18, kCard);
  strokeRounded(rt, card, 18, kBorder);
  const D2D1_RECT_F box = D2D1::RectF(152, 402, 182, 432);
  fillRounded(rt, box, 6, app.deleteData ? kGreenBright : rgb(0xFFFFFF));
  strokeRounded(rt, box, 6, app.deleteData ? kGreenBright : rgb(0x9DB8A4), 2.0F);
  if (app.deleteData) {
    drawText(app, rt, L"✓", D2D1::RectF(box.left, box.top - 2, box.right, box.bottom), 24,
             rgb(0xFFFFFF), true, DWRITE_TEXT_ALIGNMENT_CENTER);
  }
  drawText(app, rt, L"আমার সেটিংস ও ব্যক্তিগত শব্দভাণ্ডার মুছে ফেলুন",
           D2D1::RectF(198, 398, kWidth - 140, 432), 20, kInk, true);
  drawText(app, rt, L"(না চাইলে টিক চিহ্নটি খালি রাখুন)", D2D1::RectF(198, 430, kWidth - 140, 460),
           17, kMuted);
  const D2D1_RECT_F pill = D2D1::RectF(152, 466, kWidth - 152, 502);
  fillRounded(rt, pill, 18, kGreenSoft);
  drawText(app, rt, L"♥  যেকোনো সময় আবার ইনস্টল করতে পারবেন।",
           D2D1::RectF(pill.left, pill.top + 6, pill.right, pill.bottom), 18, kGreen, true,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  addButton(app, D2D1::RectF(64, 528, 252, 580), L"বাতিল করুন", 1, false);
  addButton(app, D2D1::RectF(560, 528, 816, 580), L"🗑  আনইনস্টল করুন", 8, true, !app.installing);
}

void paint(App &app, ID2D1RenderTarget *rt) {
  app.buttons.clear();
  drawBackground(rt);
  drawTitleBar(app, rt);
  switch (app.screen) {
  case Screen::Welcome:
    drawWelcome(app, rt);
    break;
  case Screen::Features:
    drawFeatures(app, rt);
    break;
  case Screen::Installing:
    drawInstalling(app, rt);
    break;
  case Screen::Update:
    drawUpdate(app, rt);
    break;
  case Screen::Done:
    drawDone(app, rt);
    break;
  case Screen::Uninstall:
    drawUninstall(app, rt);
    break;
  }
  drawButtons(app, rt);
}

// ------------------------------------------------------------- engine
int runEngine(const std::wstring &exe, const std::wstring &args, HWND notify) {
  std::wstring command = L"\"" + exe + L"\" " + args;
  STARTUPINFOW startup{};
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr,
                      &startup, &process)) {
    return -1;
  }
  // Progress from the Inno log: each completed file/registry step is
  // one line. Capped at 95 until the engine actually exits, so the
  // bar never claims completion early.
  const std::wstring logPath = args.substr(args.find(L"/LOG=") + 5);
  int last = 0;
  while (WaitForSingleObject(process.hProcess, 150) == WAIT_TIMEOUT) {
    if (notify != nullptr && logPath.size() > 6) {
      std::wstring path = logPath.substr(1, logPath.size() - 2);
      HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (file != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER size{};
        GetFileSizeEx(file, &size);
        CloseHandle(file);
        const int percent = std::min(95, 8 + static_cast<int>(size.QuadPart / 900));
        if (percent != last) {
          last = percent;
          PostMessageW(notify, kMsgProgress, static_cast<WPARAM>(percent), 0);
        }
      }
    }
  }
  DWORD exitCode = 1;
  GetExitCodeProcess(process.hProcess, &exitCode);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return static_cast<int>(exitCode);
}

void startInstall(App &app) {
  app.screen = Screen::Installing;
  app.installing = true;
  app.failed = false;
  app.progress = 4;
  InvalidateRect(app.hwnd, nullptr, FALSE);
  const std::wstring engine = app.enginePath;
  const HWND hwnd = app.hwnd;
  std::thread([engine, hwnd] {
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    const std::wstring log = std::wstring{temp} + L"suborno-setup-engine.log";
    // Silent Inno engine: rename-then-delete, no closing apps, no
    // restart. /NORESTART is belt-and-braces on AlwaysRestart=no.
    const int code =
        runEngine(engine, L"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG=\"" + log + L"\"", hwnd);
    PostMessageW(hwnd, kMsgFinished, static_cast<WPARAM>(code), 0);
  }).detach();
}

void startUninstall(App &app) {
  app.installing = true;
  InvalidateRect(app.hwnd, nullptr, FALSE);
  const std::wstring dir = installedDirectory();
  const bool deleteData = app.deleteData;
  const HWND hwnd = app.hwnd;
  std::thread([dir, deleteData, hwnd] {
    const std::wstring exe = dir + L"\\unins000.exe";
    std::wstring args = L"/VERYSILENT /SUPPRESSMSGBOXES /NORESTART";
    if (deleteData) {
      args += L" /DELETEALLDATA=1";
    }
    const int code = runEngine(exe, args, nullptr);
    PostMessageW(hwnd, kMsgFinished, static_cast<WPARAM>(code), 1);
  }).detach();
}

void onButton(App &app, int id) {
  switch (id) {
  case 1:
    DestroyWindow(app.hwnd);
    break;
  case 2:
    app.screen = Screen::Features;
    break;
  case 3:
    app.screen = app.screen == Screen::Update ? Screen::Features : Screen::Welcome;
    break;
  case 4:
    startInstall(app);
    return;
  case 5:
    app.screen = Screen::Done;
    break;
  case 6:
    app.screen = Screen::Update;
    break;
  case 7: {
    const std::wstring dir = installedDirectory();
    if (!dir.empty()) {
      ShellExecuteW(nullptr, L"open", (dir + L"\\Suborno.exe").c_str(), L"--welcome", dir.c_str(),
                    SW_SHOWNORMAL);
    }
    DestroyWindow(app.hwnd);
    return;
  }
  case 8:
    startUninstall(app);
    return;
  default:
    break;
  }
  InvalidateRect(app.hwnd, nullptr, FALSE);
}

bool ensureTarget(App &app) {
  if (app.target) {
    return true;
  }
  RECT rect{};
  GetClientRect(app.hwnd, &rect);
  const D2D1_SIZE_U size = D2D1::SizeU(static_cast<UINT32>(rect.right - rect.left),
                                       static_cast<UINT32>(rect.bottom - rect.top));
  return SUCCEEDED(app.d2d->CreateHwndRenderTarget(D2D1::RenderTargetProperties(),
                                                   D2D1::HwndRenderTargetProperties(app.hwnd, size),
                                                   app.target.put()));
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  App &app = g_app;
  switch (message) {
  case WM_PAINT: {
    PAINTSTRUCT paintStruct{};
    BeginPaint(hwnd, &paintStruct);
    if (ensureTarget(app)) {
      app.target->BeginDraw();
      paint(app, app.target.get());
      if (app.target->EndDraw() == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
        app.target.reset();
      }
    }
    EndPaint(hwnd, &paintStruct);
    return 0;
  }
  case WM_MOUSEMOVE: {
    const float x = static_cast<float>(LOWORD(lParam));
    const float y = static_cast<float>(HIWORD(lParam));
    int hover = -1;
    for (const Button &button : app.buttons) {
      if (x >= button.rect.left && x <= button.rect.right && y >= button.rect.top &&
          y <= button.rect.bottom && button.enabled) {
        hover = button.id;
      }
    }
    if (hover != app.hoverId) {
      app.hoverId = hover;
      SetCursor(LoadCursorW(nullptr, hover >= 0 ? IDC_HAND : IDC_ARROW));
      InvalidateRect(hwnd, nullptr, FALSE);
    }
    return 0;
  }
  case WM_LBUTTONDOWN: {
    const float x = static_cast<float>(LOWORD(lParam));
    const float y = static_cast<float>(HIWORD(lParam));
    if (app.screen == Screen::Uninstall && x >= 140 && x <= 760 && y >= 392 && y <= 442) {
      app.deleteData = !app.deleteData;
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    if (y < 52 && x > kWidth - 60) {
      DestroyWindow(hwnd);
      return 0;
    }
    for (const Button &button : app.buttons) {
      if (button.enabled && x >= button.rect.left && x <= button.rect.right &&
          y >= button.rect.top && y <= button.rect.bottom) {
        onButton(app, button.id);
        return 0;
      }
    }
    if (y < 52) {
      ReleaseCapture();
      SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
    return 0;
  }
  case WM_KEYDOWN:
    if (wParam == VK_ESCAPE && !app.installing) {
      DestroyWindow(hwnd);
    } else if (wParam == VK_TAB && !app.buttons.empty()) {
      app.focusId = app.buttons.front().id;
      for (std::size_t i = 0; i < app.buttons.size(); ++i) {
        if (app.buttons[i].id == app.focusId && i + 1 < app.buttons.size()) {
          app.focusId = app.buttons[i + 1].id;
          break;
        }
      }
      InvalidateRect(hwnd, nullptr, FALSE);
    } else if (wParam == VK_RETURN && app.focusId >= 0) {
      onButton(app, app.focusId);
    }
    return 0;
  case kMsgProgress:
    app.progress = static_cast<int>(wParam);
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  case kMsgFinished: {
    app.installing = false;
    const int code = static_cast<int>(wParam);
    if (lParam == 1) { // uninstall finished
      if (code == 0) {
        DestroyWindow(hwnd);
      } else {
        app.failed = true;
        InvalidateRect(hwnd, nullptr, FALSE);
      }
      return 0;
    }
    if (code == 0) {
      app.progress = 100;
      app.screen = Screen::Update;
    } else {
      app.failed = true;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  }
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  default:
    return DefWindowProcW(hwnd, message, wParam, lParam);
  }
}

// Offscreen PNG of one screen: the visual-regression evidence path.
// CI renders all six and compares against the approved baseline
// (SSIM >= 0.99, pixel diff <= 1%); a human eyeball is not the gate.
int saveScreenshot(App &app, const std::wstring &path) {
  ComPtr<IWICImagingFactory> wic;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                              IID_PPV_ARGS(wic.put())))) {
    return 2;
  }
  ComPtr<IWICBitmap> bitmap;
  if (FAILED(wic->CreateBitmap(static_cast<UINT>(kWidth), static_cast<UINT>(kHeight),
                               GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnDemand,
                               bitmap.put()))) {
    return 2;
  }
  ComPtr<ID2D1RenderTarget> rt;
  const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
      D2D1_RENDER_TARGET_TYPE_DEFAULT,
      D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
  if (FAILED(app.d2d->CreateWicBitmapRenderTarget(bitmap.get(), props, rt.put()))) {
    return 2;
  }
  rt->BeginDraw();
  paint(app, rt.get());
  if (FAILED(rt->EndDraw())) {
    return 2;
  }
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;
  if (FAILED(wic->CreateStream(stream.put())) ||
      FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) ||
      FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put())) ||
      FAILED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache)) ||
      FAILED(encoder->CreateNewFrame(frame.put(), nullptr)) || FAILED(frame->Initialize(nullptr)) ||
      FAILED(frame->SetSize(static_cast<UINT>(kWidth), static_cast<UINT>(kHeight)))) {
    return 2;
  }
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
  frame->SetPixelFormat(&format);
  if (FAILED(frame->WriteSource(bitmap.get(), nullptr)) || FAILED(frame->Commit()) ||
      FAILED(encoder->Commit())) {
    return 2;
  }
  return 0;
}

Screen screenByName(const std::wstring &name, bool &ok) {
  ok = true;
  if (name == L"welcome") {
    return Screen::Welcome;
  }
  if (name == L"features") {
    return Screen::Features;
  }
  if (name == L"installing") {
    return Screen::Installing;
  }
  if (name == L"update") {
    return Screen::Update;
  }
  if (name == L"done") {
    return Screen::Done;
  }
  if (name == L"uninstall") {
    return Screen::Uninstall;
  }
  ok = false;
  return Screen::Welcome;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  App &app = g_app;
  D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, app.d2d.put());
  DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                      reinterpret_cast<IUnknown **>(app.dwrite.put()));
  if (!app.d2d || !app.dwrite) {
    return 2;
  }
  app.enginePath = exeDirectory() + L"Suborno-Setup-engine.exe";

  std::wstring screenshot;
  int argc = 0;
  LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  for (int i = 1; argv != nullptr && i < argc; ++i) {
    const std::wstring arg = argv[i];
    if (arg == L"--uninstall") {
      app.uninstallMode = true;
      app.screen = Screen::Uninstall;
    } else if (arg.rfind(L"--engine=", 0) == 0) {
      app.enginePath = arg.substr(9);
    } else if (arg.rfind(L"--screen=", 0) == 0) {
      bool ok = false;
      app.screen = screenByName(arg.substr(9), ok);
      if (app.screen == Screen::Installing) {
        app.progress = 72; // reference frame for the baseline shot
      }
    } else if (arg.rfind(L"--screenshot=", 0) == 0) {
      screenshot = arg.substr(13);
    }
  }
  if (argv != nullptr) {
    LocalFree(argv);
  }
  if (!screenshot.empty()) {
    const int code = saveScreenshot(app, screenshot);
    CoUninitialize();
    return code;
  }

  WNDCLASSW windowClass{};
  windowClass.lpfnWndProc = wndProc;
  windowClass.hInstance = instance;
  windowClass.lpszClassName = L"SubornoNativeInstaller";
  windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  RegisterClassW(&windowClass);
  const int x = (GetSystemMetrics(SM_CXSCREEN) - static_cast<int>(kWidth)) / 2;
  const int y = (GetSystemMetrics(SM_CYSCREEN) - static_cast<int>(kHeight)) / 2;
  app.hwnd = CreateWindowExW(0, windowClass.lpszClassName, L"সুবর্ণ সেটআপ", WS_POPUP, x, y,
                             static_cast<int>(kWidth), static_cast<int>(kHeight), nullptr, nullptr,
                             instance, nullptr);
  if (app.hwnd == nullptr) {
    return 2;
  }
  ShowWindow(app.hwnd, showCommand);
  UpdateWindow(app.hwnd);
  MSG message{};
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  CoUninitialize();
  return static_cast<int>(message.wParam);
}
