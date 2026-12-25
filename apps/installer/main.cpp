// SPDX-FileCopyrightText: 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Suborno full custom native installer window (Win32 + Direct2D +
// DirectWrite). The same executable contains the embedded payload and
// the native install/upgrade/uninstall engine in InstallerEngine.cpp;
// there is no sibling or third-party installer engine.
//
// Modes:
//   (default)              install flow: welcome -> features ->
//                          installing -> update -> done
//   --uninstall            uninstall screen
//   --silent               no window; documented CI/deployment mode
//   --install-dir=<path>   custom install directory
//   --log=<path>           setup log path
//   --desktop-icon         create the optional desktop shortcut
//   --delete-all-data      uninstall settings/learned words too
//   --verify-payload       verify embedded payload and exit
//   --screen=<name>        open one screen (visual regression)
//   --screenshot=<path>    render that screen to PNG and exit
// Legacy silent spellings are accepted by this own parser for CI
// compatibility; they do not invoke any external installer.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "InstallerEngine.h"

#include <d2d1.h>
#include <dwrite.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wincodec.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr float kWidth = 880.0F;
constexpr float kHeight = 620.0F;
std::wstring bengaliVersion() {
  std::wstring result;
  for (const wchar_t ch : std::wstring(suborno::installer::kProductVersion)) {
    if (ch >= L'0' && ch <= L'9') {
      result.push_back(static_cast<wchar_t>(0x09E6 + (ch - L'0')));
    } else {
      result.push_back(ch);
    }
  }
  return result;
}
constexpr UINT kMsgProgress = WM_APP + 1;
constexpr UINT kMsgFinished = WM_APP + 2;

enum class Screen { Welcome, Features, Installing, Update, Done, Uninstall, UpdateNotification };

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

Color kGreen = rgb(0x0B7A43);
Color kGreenBright = rgb(0x16A34A);
Color kGreenSoft = rgb(0xE7F6EC);
Color kRed = rgb(0xC62828);
Color kPink = rgb(0xF8BBD0);
Color kInk = rgb(0x1F2937);
Color kMuted = rgb(0x5B6B5E);
Color kCard = rgb(0xFFFFFF);
Color kBorder = rgb(0xD7E8DC);
Color kTrack = rgb(0xE3EDE5);
Color kBackground = rgb(0xF7FBF7);
Color kOnAccent = rgb(0xFFFFFF);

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
  bool desktopIcon = false;
  bool desktopIconChanged = false;
  bool installing = false;
  bool failed = false;
  int progress = 0; // 0..100, from the engine log, never fake-complete
  suborno::installer::Options options;
  std::wstring statusLine;
  std::wstring errorMessage;
  float scale = 1.0F;
  int exitCode = 0;
  std::vector<Button> buttons;
  int hoverId = -1;
  int focusId = -1;
  ComPtr<ID2D1Factory> d2d;
  ComPtr<IDWriteFactory> dwrite;
  ComPtr<ID2D1HwndRenderTarget> target;
};

App g_app;

std::wstring installedDirectory() {
  return suborno::installer::RecordedInstallDirectory();
}

void applyTheme(const std::wstring &theme) {
  if (theme == L"dark") {
    kGreen = rgb(0x2FBF71);
    kGreenBright = rgb(0x2FBF71);
    kGreenSoft = rgb(0x18211C);
    kRed = rgb(0xFF6B6B);
    kPink = rgb(0x5A2A35);
    kInk = rgb(0xF2F7F3);
    kMuted = rgb(0xA9BDB0);
    kCard = rgb(0x18211C);
    kBorder = rgb(0x334139);
    kTrack = rgb(0x26332C);
    kBackground = rgb(0x101613);
    kOnAccent = rgb(0x06281A);
  } else if (theme == L"green") {
    kGreen = rgb(0x35D07F);
    kGreenBright = rgb(0x35D07F);
    kGreenSoft = rgb(0x0B5A3A);
    kRed = rgb(0xFF8A80);
    kPink = rgb(0x14532D);
    kInk = rgb(0xFFFFFF);
    kMuted = rgb(0xCDEBDA);
    kCard = rgb(0x0B5A3A);
    kBorder = rgb(0x1E7A52);
    kTrack = rgb(0x15915F);
    kBackground = rgb(0x06402A);
    kOnAccent = rgb(0x04301E);
  }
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
  rt->Clear(kBackground.d2d());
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
    Color fill = button.primary ? kGreenBright : kCard;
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
        19, button.primary && button.enabled ? kOnAccent : kInk, true,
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
  const D2D1_RECT_F pill = D2D1::RectF(64, 452, 452, 496);
  fillRounded(rt, pill, 22, kGreenSoft);
  drawText(app, rt, std::wstring{L"✓  সংস্করণ "} + bengaliVersion() + L"  •  Windows 10 / 11",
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
    const D2D1_RECT_F card = D2D1::RectF(x, 252, x + 224, 448);
    fillRounded(rt, card, 18, kCard);
    strokeRounded(rt, card, 18, kBorder);
    fillEllipse(rt, x + 112, 322, 40, 40, cards[i].tint);
    drawText(app, rt, cards[i].icon, D2D1::RectF(x + 62, 292, x + 162, 356), 40, kGreen, true,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    drawText(app, rt, cards[i].title, D2D1::RectF(x + 12, 376, x + 212, 412), 23, kInk, true,
             DWRITE_TEXT_ALIGNMENT_CENTER);
    drawText(app, rt, cards[i].body, D2D1::RectF(x + 12, 408, x + 212, 448), 16, kMuted, false,
             DWRITE_TEXT_ALIGNMENT_CENTER);
  }
  const D2D1_RECT_F desktopBox = D2D1::RectF(84, 466, 112, 494);
  fillRounded(rt, desktopBox, 6, app.desktopIcon ? kGreenBright : kCard);
  strokeRounded(rt, desktopBox, 6, app.focusId == 9 ? kGreen : kBorder,
                app.focusId == 9 ? 2.0F : 1.0F);
  if (app.desktopIcon) {
    drawText(app, rt, L"✓",
             D2D1::RectF(desktopBox.left, desktopBox.top - 2, desktopBox.right, desktopBox.bottom),
             24, kOnAccent, true, DWRITE_TEXT_ALIGNMENT_CENTER);
  }
  drawText(app, rt, L"ডেস্কটপে সুবর্ণের আইকন রাখুন", D2D1::RectF(124, 468, 430, 500), 18, kInk, true);
  drawText(app, rt, L"✓ হালকা ও দ্রুত  •  ✓ ইন্টারনেট ছাড়াই  •  সম্পূর্ণ ফ্রি",
           D2D1::RectF(430, 468, kWidth - 84, 500), 17, kGreen, true,
           DWRITE_TEXT_ALIGNMENT_TRAILING);
  addButton(app, D2D1::RectF(64, 528, 252, 580), L"←  পূর্ববর্তী", 3, false);
  addButton(app, D2D1::RectF(612, 528, 816, 580), L"পরবর্তী  →", 4, true);
}

void drawInstalling(App &app, ID2D1RenderTarget *rt) {
  drawLogo(app, rt, kWidth / 2, 108, 32);
  drawText(app, rt,
           app.failed ? (app.uninstallMode ? L"আনইনস্টল শেষ হয়নি" : L"ইনস্টল শেষ হয়নি")
                      : (app.uninstallMode ? L"আনইনস্টল হচ্ছে..." : L"ইনস্টল হচ্ছে..."),
           D2D1::RectF(140, 156, kWidth - 140, 210), 38, kInk, true, DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(
      app, rt,
      app.failed ? (app.errorMessage.empty() ? L"চিন্তা নেই — সেটিংস নিরাপদ আছে। আবার চেষ্টা করুন।"
                                             : app.errorMessage)
                 : L"অনুগ্রহ করে একটু অপেক্ষা করুন।",
      D2D1::RectF(140, 208, kWidth - 140, 244), 20, kMuted, false, DWRITE_TEXT_ALIGNMENT_CENTER);
  const D2D1_RECT_F track = D2D1::RectF(84, 272, kWidth - 84, 302);
  fillRounded(rt, track, 15, kTrack);
  const float filled =
      (track.right - track.left) * static_cast<float>(std::clamp(app.progress, 0, 100)) / 100.0F;
  if (filled > 30.0F) {
    fillRounded(rt, D2D1::RectF(track.left, track.top, track.left + filled, track.bottom), 15,
                kGreenBright);
  }
  drawText(app, rt,
           (app.uninstallMode ? L"আনইনস্টল হচ্ছে  •  " : L"ইনস্টল হচ্ছে  •  ") +
               std::to_wstring(app.progress) + L"%",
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
  fillRounded(rt, pill, 19, kCard);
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
  drawText(app, rt, L"সুবর্ণ প্রস্তুত", D2D1::RectF(90, 150, kWidth - 90, 206), 37, kInk, true,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"ইনস্টল শেষ হয়েছে।\nপুনরায় চালু করার প্রয়োজন নেই।",
           D2D1::RectF(190, 208, kWidth - 190, 272), 20, kMuted, false,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  const D2D1_RECT_F card = D2D1::RectF(120, 292, kWidth - 120, 392);
  fillRounded(rt, card, 18, kCard);
  strokeRounded(rt, card, 18, kBorder);
  drawCheck(app, rt, 178, 342, 27, true);
  drawText(app, rt, L"সুবর্ণ বাংলা কীবোর্ড", D2D1::RectF(224, 312, 560, 348), 24, kInk, true);
  drawText(app, rt, std::wstring{L"সংস্করণ "} + bengaliVersion(), D2D1::RectF(224, 348, 560, 380),
           18, kMuted);
  const D2D1_RECT_F badge = D2D1::RectF(592, 322, 732, 362);
  fillRounded(rt, badge, 12, kGreenSoft);
  drawText(app, rt, L"✓ প্রস্তুত", D2D1::RectF(badge.left, badge.top + 7, badge.right, badge.bottom),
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

void drawUpdateNotification(App &app, ID2D1RenderTarget *rt) {
  drawKeyboardBackdrop(app, rt, 500, 330, 0.78F, 0.38F);
  drawLogo(app, rt, kWidth / 2, 104, 32);
  drawText(app, rt, L"নতুন আপডেট এসেছে", D2D1::RectF(120, 150, kWidth - 120, 206), 38, kInk, true,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  drawText(app, rt, L"সুবর্ণের নতুন সংস্করণ প্রস্তুত।\nআপনার সেটিংস ও শেখা শব্দ ঠিক থাকবে।",
           D2D1::RectF(170, 210, kWidth - 170, 276), 20, kMuted, false,
           DWRITE_TEXT_ALIGNMENT_CENTER);
  const D2D1_RECT_F card = D2D1::RectF(150, 300, kWidth - 150, 430);
  fillRounded(rt, card, 18, kCard);
  strokeRounded(rt, card, 18, kBorder);
  drawCheck(app, rt, 205, 365, 27, true);
  drawText(app, rt, L"সুবর্ণ বাংলা কীবোর্ড", D2D1::RectF(250, 326, 650, 364), 25, kInk, true);
  drawText(app, rt, std::wstring{L"সংস্করণ "} + bengaliVersion() + L"  •  পুনরায় চালু লাগবে না",
           D2D1::RectF(250, 366, 680, 402), 19, kMuted);
  addButton(app, D2D1::RectF(64, 528, 252, 580), L"পরে", 1, false);
  addButton(app, D2D1::RectF(540, 528, 816, 580), L"এখন আপডেট করুন  →", 4, true);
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
  fillRounded(rt, input, 12, kCard);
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
  fillRounded(rt, box, 6, app.deleteData ? kGreenBright : kCard);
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
  case Screen::UpdateNotification:
    drawUpdateNotification(app, rt);
    break;
  }
  drawButtons(app, rt);
}

// ------------------------------------------------------------- engine
struct ProgressMessage {
  int percent = 0;
  std::wstring message;
};

struct FinishedMessage {
  int code = 1;
  bool uninstall = false;
  std::wstring error;
};

void postProgress(HWND hwnd, int percent, const std::wstring &message) {
  auto *payload = new ProgressMessage{percent, message};
  if (!PostMessageW(hwnd, kMsgProgress, 0, reinterpret_cast<LPARAM>(payload))) {
    delete payload;
  }
}

void startInstall(App &app) {
  if (app.installing) {
    return;
  }
  app.screen = Screen::Installing;
  app.installing = true;
  app.failed = false;
  app.errorMessage.clear();
  app.progress = 2;
  app.options.uninstall = false;
  if (app.desktopIconChanged) {
    app.options.desktopIcon = app.desktopIcon;
    app.options.desktopIconSpecified = true;
  }
  const suborno::installer::Options options = app.options;
  const HWND hwnd = app.hwnd;
  InvalidateRect(app.hwnd, nullptr, FALSE);
  std::thread([options, hwnd] {
    std::wstring error;
    const int code = suborno::installer::RunInstall(
        options,
        [hwnd](int percent, const std::wstring &message) { postProgress(hwnd, percent, message); },
        error);
    auto *payload = new FinishedMessage{code, false, error};
    if (!PostMessageW(hwnd, kMsgFinished, 0, reinterpret_cast<LPARAM>(payload))) {
      delete payload;
    }
  }).detach();
}

void startUninstall(App &app) {
  if (app.installing) {
    return;
  }
  app.screen = Screen::Installing;
  app.installing = true;
  app.failed = false;
  app.errorMessage.clear();
  app.progress = 2;
  app.options.uninstall = true;
  app.options.deleteAllData = app.deleteData;
  const suborno::installer::Options options = app.options;
  const HWND hwnd = app.hwnd;
  InvalidateRect(app.hwnd, nullptr, FALSE);
  std::thread([options, hwnd] {
    std::wstring error;
    const int code = suborno::installer::RunUninstall(
        options,
        [hwnd](int percent, const std::wstring &message) { postProgress(hwnd, percent, message); },
        error);
    auto *payload = new FinishedMessage{code, true, error};
    if (!PostMessageW(hwnd, kMsgFinished, 0, reinterpret_cast<LPARAM>(payload))) {
      delete payload;
    }
  }).detach();
}

void onButton(App &app, int id) {
  if (app.installing) {
    return;
  }
  switch (id) {
  case 1:
    if (app.screen == Screen::Welcome || app.screen == Screen::Uninstall ||
        app.screen == Screen::UpdateNotification) {
      app.exitCode = ERROR_CANCELLED;
    }
    DestroyWindow(app.hwnd);
    break;
  case 2:
    app.screen = Screen::Features;
    break;
  case 3:
    app.screen = app.screen == Screen::Update ? Screen::Features : Screen::Welcome;
    break;
  case 4:
    if (app.failed && app.uninstallMode) {
      startUninstall(app);
    } else {
      startInstall(app);
    }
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
      app.target->SetTransform(D2D1::Matrix3x2F::Scale(app.scale, app.scale));
      paint(app, app.target.get());
      if (app.target->EndDraw() == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
        app.target.reset();
      }
    }
    EndPaint(hwnd, &paintStruct);
    return 0;
  }
  case WM_MOUSEMOVE: {
    const float x = static_cast<float>(static_cast<short>(LOWORD(lParam))) / app.scale;
    const float y = static_cast<float>(static_cast<short>(HIWORD(lParam))) / app.scale;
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
    const float x = static_cast<float>(static_cast<short>(LOWORD(lParam))) / app.scale;
    const float y = static_cast<float>(static_cast<short>(HIWORD(lParam))) / app.scale;
    if (app.screen == Screen::Features && x >= 76 && x <= 440 && y >= 458 && y <= 504) {
      app.desktopIcon = !app.desktopIcon;
      app.desktopIconChanged = true;
      app.focusId = 9;
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    if (app.screen == Screen::Uninstall && x >= 140 && x <= 760 && y >= 392 && y <= 442) {
      app.deleteData = !app.deleteData;
      app.focusId = 10;
      InvalidateRect(hwnd, nullptr, FALSE);
      return 0;
    }
    if (y < 52 && x > kWidth - 60) {
      if (!app.installing) {
        if (app.screen == Screen::Welcome || app.screen == Screen::Uninstall) {
          app.exitCode = ERROR_CANCELLED;
        }
        DestroyWindow(hwnd);
      }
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
  case WM_KEYDOWN: {
    if (wParam == VK_ESCAPE && !app.installing) {
      DestroyWindow(hwnd);
    } else if (wParam == VK_TAB) {
      std::vector<int> focusable;
      if (app.screen == Screen::Features) {
        focusable.push_back(9);
      }
      if (app.screen == Screen::Uninstall) {
        focusable.push_back(10);
      }
      for (const Button &button : app.buttons) {
        if (button.enabled) {
          focusable.push_back(button.id);
        }
      }
      if (!focusable.empty()) {
        const bool backwards = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        std::size_t index = 0;
        for (std::size_t i = 0; i < focusable.size(); ++i) {
          if (focusable[i] == app.focusId) {
            index = backwards ? (i + focusable.size() - 1U) % focusable.size()
                              : (i + 1U) % focusable.size();
            break;
          }
        }
        app.focusId = focusable[index];
        InvalidateRect(hwnd, nullptr, FALSE);
      }
    } else if ((wParam == VK_RETURN || wParam == VK_SPACE) && app.focusId >= 0) {
      if (app.focusId == 9) {
        app.desktopIcon = !app.desktopIcon;
        app.desktopIconChanged = true;
        InvalidateRect(hwnd, nullptr, FALSE);
      } else if (app.focusId == 10) {
        app.deleteData = !app.deleteData;
        InvalidateRect(hwnd, nullptr, FALSE);
      } else {
        onButton(app, app.focusId);
      }
    }
    return 0;
  }
  case WM_DPICHANGED: {
    app.scale = static_cast<float>(LOWORD(wParam)) / 96.0F;
    const RECT *suggested = reinterpret_cast<const RECT *>(lParam);
    if (suggested != nullptr) {
      SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                   suggested->right - suggested->left, suggested->bottom - suggested->top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
    }
    app.target.reset();
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  }
  case kMsgProgress: {
    std::unique_ptr<ProgressMessage> payload(reinterpret_cast<ProgressMessage *>(lParam));
    if (payload) {
      app.progress = payload->percent;
      app.statusLine = payload->message;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
    return 0;
  }
  case kMsgFinished: {
    std::unique_ptr<FinishedMessage> payload(reinterpret_cast<FinishedMessage *>(lParam));
    app.installing = false;
    const int code = payload ? payload->code : 1;
    app.exitCode = code;
    const bool uninstall = payload && payload->uninstall;
    app.errorMessage = payload ? payload->error : L"";
    if (uninstall) {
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
  case WM_CLOSE:
    if (!app.installing) {
      DestroyWindow(hwnd);
    }
    return 0;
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
  if (name == L"update-notification") {
    return Screen::UpdateNotification;
  }
  ok = false;
  return Screen::Welcome;
}

bool valueAfter(const std::wstring &arg, const wchar_t *prefix, std::wstring &value) {
  const std::wstring key = prefix;
  if (!arg.starts_with(key)) {
    return false;
  }
  value = arg.substr(key.size());
  return true;
}

std::wstring savedThemeName() {
  DWORD theme = 6;
  DWORD bytes = sizeof(theme);
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Suborno", L"Theme", RRF_RT_REG_DWORD, nullptr,
                   &theme, &bytes) != ERROR_SUCCESS) {
    return L"light";
  }
  if (theme == 10) {
    return L"green";
  }
  if (theme == 6 || theme == 4 || theme == 7 || theme == 8) {
    return L"light";
  }
  return L"dark";
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand) {
  SetDllDirectoryW(L"");
  SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  App &app = g_app;
  std::wstring screenshot;
  std::wstring theme = savedThemeName();
  std::wstring statusId;
  bool elevatedWorker = false;
  bool verifyPayload = false;
  bool help = false;
  std::wstring parseError;
  int argc = 0;
  LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  for (int i = 1; argv != nullptr && i < argc; ++i) {
    const std::wstring arg = argv[i];
    std::wstring value;
    if (arg == L"--uninstall" || arg == L"/UNINSTALL") {
      app.uninstallMode = true;
      app.options.uninstall = true;
      app.screen = Screen::Uninstall;
    } else if (arg == L"--silent" || arg == L"--quiet" || arg == L"/SILENT" ||
               arg == L"/VERYSILENT") {
      app.options.silent = true;
      if (arg == L"/VERYSILENT") {
        app.options.suppressMessageBoxes = true;
      }
    } else if (arg == L"--suppress-message-boxes" || arg == L"/SUPPRESSMSGBOXES") {
      app.options.suppressMessageBoxes = true;
    } else if (arg == L"/NORESTART" || arg == L"/SP-") {
      // Accepted for compatibility. This engine never demands restart.
    } else if (valueAfter(arg, L"--install-dir=", value) || valueAfter(arg, L"/DIR=", value)) {
      app.options.installDir = value;
    } else if (valueAfter(arg, L"--log=", value) || valueAfter(arg, L"/LOG=", value)) {
      app.options.logPath = value;
    } else if (arg == L"--desktop-icon" || arg == L"--desktop-icon=1") {
      app.desktopIcon = true;
      app.options.desktopIcon = true;
      app.options.desktopIconSpecified = true;
    } else if (arg == L"--desktop-icon=0") {
      app.desktopIcon = false;
      app.options.desktopIcon = false;
      app.options.desktopIconSpecified = true;
    } else if (arg == L"--delete-all-data" || arg == L"/DELETEALLDATA=1" ||
               arg == L"/DELETEALLDATA") {
      app.deleteData = true;
      app.options.deleteAllData = true;
    } else if (arg == L"--verify-payload") {
      verifyPayload = true;
    } else if (arg == L"--elevated-worker") {
      elevatedWorker = true;
    } else if (valueAfter(arg, L"--operation=", value)) {
      app.options.uninstall = value == L"uninstall";
      app.uninstallMode = app.options.uninstall;
      if (value != L"install" && value != L"uninstall") {
        parseError = L"অজানা operation: " + value;
      }
    } else if (valueAfter(arg, L"--status-id=", value)) {
      statusId = value;
    } else if (valueAfter(arg, L"--theme=", value)) {
      theme = value;
    } else if (valueAfter(arg, L"--screen=", value)) {
      bool ok = false;
      app.screen = screenByName(value, ok);
      if (!ok) {
        parseError = L"অজানা screen: " + value;
      }
      if (app.screen == Screen::Installing) {
        app.progress = 72;
      }
      if (app.screen == Screen::Uninstall) {
        app.uninstallMode = true;
      }
    } else if (valueAfter(arg, L"--screenshot=", value)) {
      screenshot = value;
    } else if (arg == L"--help" || arg == L"-h" || arg == L"/?") {
      help = true;
    } else {
      parseError = L"অজানা option: " + arg;
    }
  }
  if (argv != nullptr) {
    LocalFree(argv);
  }
  if (!parseError.empty()) {
    if (!app.options.suppressMessageBoxes) {
      MessageBoxW(nullptr, parseError.c_str(), L"সুবর্ণ সেটআপ", MB_OK | MB_ICONERROR);
    }
    CoUninitialize();
    return 2;
  }
  if (help) {
    if (!app.options.suppressMessageBoxes) {
      MessageBoxW(nullptr,
                  L"Suborno-Setup-x64.exe [--uninstall] [--silent] "
                  L"[--install-dir=<path>] [--log=<path>] [--desktop-icon] "
                  L"[--delete-all-data] [--verify-payload]",
                  L"সুবর্ণ সেটআপ", MB_OK | MB_ICONINFORMATION);
    }
    CoUninitialize();
    return 0;
  }
  if (elevatedWorker) {
    const int code = suborno::installer::RunElevatedWorker(app.options, statusId);
    CoUninitialize();
    return code;
  }
  if (verifyPayload) {
    std::wstring version;
    std::wstring error;
    const bool ok = suborno::installer::VerifyOwnPayload(version, error);
    if (!ok && !app.options.suppressMessageBoxes) {
      MessageBoxW(nullptr, error.c_str(), L"সুবর্ণ সেটআপ", MB_OK | MB_ICONERROR);
    }
    CoUninitialize();
    return ok ? 0 : 1;
  }
  if (app.options.silent) {
    std::wstring error;
    const int code = app.options.uninstall
                         ? suborno::installer::RunUninstall(app.options, nullptr, error)
                         : suborno::installer::RunInstall(app.options, nullptr, error);
    CoUninitialize();
    return code;
  }
  if (!app.uninstallMode &&
      suborno::installer::IsDowngrade(suborno::installer::RecordedInstalledVersion()) &&
      screenshot.empty()) {
    const int answer = MessageBoxW(nullptr,
                                   L"কম্পিউটারে সুবর্ণের নতুন সংস্করণ আছে। পুরোনো সংস্করণ বসালে "
                                   L"কিছু সুবিধা কমতে পারে। তবুও চালিয়ে যাবেন?",
                                   L"সুবর্ণ সেটআপ", MB_YESNO | MB_ICONQUESTION);
    if (answer != IDYES) {
      CoUninitialize();
      return ERROR_CANCELLED;
    }
  }

  if (!app.options.desktopIconSpecified) {
    wchar_t publicDesktop[MAX_PATH]{};
    if (SHGetFolderPathW(nullptr, CSIDL_COMMON_DESKTOPDIRECTORY, nullptr, SHGFP_TYPE_CURRENT,
                         publicDesktop) == S_OK) {
      const std::wstring shortcut = std::wstring(publicDesktop) + L"\\Suborno IME.lnk";
      app.desktopIcon = GetFileAttributesW(shortcut.c_str()) != INVALID_FILE_ATTRIBUTES;
    }
  } else {
    app.desktopIconChanged = true;
  }
  applyTheme(theme);
  D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, app.d2d.put());
  DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                      reinterpret_cast<IUnknown **>(app.dwrite.put()));
  if (!app.d2d || !app.dwrite) {
    CoUninitialize();
    return 2;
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
  windowClass.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
  RegisterClassW(&windowClass);
  app.hwnd = CreateWindowExW(0, windowClass.lpszClassName, L"সুবর্ণ সেটআপ", WS_POPUP, CW_USEDEFAULT,
                             CW_USEDEFAULT, static_cast<int>(kWidth), static_cast<int>(kHeight),
                             nullptr, nullptr, instance, nullptr);
  if (app.hwnd == nullptr) {
    CoUninitialize();
    return 2;
  }
  app.scale = static_cast<float>(GetDpiForWindow(app.hwnd)) / 96.0F;
  RECT workArea{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
  const int workWidth = workArea.right - workArea.left;
  const int workHeight = workArea.bottom - workArea.top;
  if (workWidth > 0 && workHeight > 0) {
    const float maxScaleX = static_cast<float>(workWidth) / kWidth;
    const float maxScaleY = static_cast<float>(workHeight) / kHeight;
    app.scale = std::min(app.scale, std::min(maxScaleX, maxScaleY));
  }
  const int width = static_cast<int>(kWidth * app.scale);
  const int height = static_cast<int>(kHeight * app.scale);
  const int x = workArea.left + std::max(0, (workWidth - width) / 2);
  const int y = workArea.top + std::max(0, (workHeight - height) / 2);
  SetWindowPos(app.hwnd, nullptr, x, y, width, height, SWP_NOZORDER);
  ShowWindow(app.hwnd, showCommand);
  UpdateWindow(app.hwnd);
  SetFocus(app.hwnd);
  MSG message{};
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  const int exitCode = app.exitCode;
  CoUninitialize();
  return exitCode;
}
