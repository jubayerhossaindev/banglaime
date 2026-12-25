// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
//
// Clean-room implementation from the Suborno candidate-list behaviour
// contract and Microsoft Win32/TSF documentation.

#include "CandidateWindow.h"

#include "CandidateAnimation.h"

#include "../../Theme.h"
#include "DllWindowClass.h"
#include "Globals.h"
#include "com/ComPtr.h"

#include <UIAutomation.h>
#include <algorithm>
#include <array>
#include <memory>
#include <oleacc.h>
#include <strsafe.h>
#include <utility>

namespace suborno::tsf {
namespace {

// Number keys 1..6 pick an entry, so the list never shows more.
constexpr size_t kMaxEntries = 9;
constexpr wchar_t kClassBaseName[] = L"SubornoIMECandidateWindow";

// Versioned, refcounted registration: a fixed name would survive a DLL
// unload/reload in the host process with a stale window procedure.
DllWindowClass &CandidateClass() {
  static DllWindowClass windowClass;
  return windowClass;
}
constexpr wchar_t kBaseTitle[] = L"Suborno Candidate List";

// Scale a 96-DPI design value to the window's current DPI.
int Scale(int designValue, UINT dpi) noexcept {
  return MulDiv(designValue, static_cast<int>(dpi), 96);
}

// Accessibility/title label only: painting draws the number badge and
// the entry text separately, so the number must not be baked into the
// painted string (that would show it twice).
std::wstring LabelFor(size_t index, const std::wstring &text) {
  return std::to_wstring(index + 1) + L". " + text;
}

// Show animation: short slide+fade, only on the hidden->shown edge.
// Duration/easing/gate live in CandidateAnimation.h so the portable
// tests pin them; this file only drives the timer and the window.
constexpr UINT_PTR kAnimTimerId = 1;
constexpr DWORD kAnimDurationMs = candidate_anim::kDurationMs;
constexpr UINT kAnimFrameMs = candidate_anim::kFrameMs;
constexpr int kAnimSlidePx = candidate_anim::kSlidePx;
constexpr unsigned char kAnimStartAlpha = candidate_anim::kStartAlpha;

// Respect the Windows "animate controls/elements" setting
// (reduced-motion users get an instant show).
bool ClientAreaAnimationEnabled() noexcept {
  BOOL enabled = TRUE;
  if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) == FALSE) {
    return true;
  }
  return enabled != FALSE;
}

// Minimal RAII owners so every GDI object is released on all paths.
struct GdiDeleter {
  void operator()(HGDIOBJ object) const noexcept {
    if (object != nullptr) {
      DeleteObject(object);
    }
  }
};
using GdiPtr = std::unique_ptr<std::remove_pointer_t<HGDIOBJ>, GdiDeleter>;

struct DcDeleter {
  void operator()(HDC dc) const noexcept {
    if (dc != nullptr) {
      DeleteDC(dc);
    }
  }
};
using DcPtr = std::unique_ptr<std::remove_pointer_t<HDC>, DcDeleter>;

// Selects an object into a DC and restores the previous one on scope exit.
class ScopedSelect {
public:
  ScopedSelect(HDC dc, HGDIOBJ object) noexcept : dc_(dc), previous_(nullptr) {
    if (dc_ != nullptr && object != nullptr) {
      previous_ = SelectObject(dc_, object);
      if (previous_ == HGDI_ERROR) {
        previous_ = nullptr;
      }
    }
  }
  ~ScopedSelect() {
    if (previous_ != nullptr) {
      SelectObject(dc_, previous_);
    }
  }
  ScopedSelect(const ScopedSelect &) = delete;
  ScopedSelect &operator=(const ScopedSelect &) = delete;

private:
  HDC dc_;
  HGDIOBJ previous_;
};

RECT WorkAreaForRect(const RECT &anchor) noexcept {
  RECT work{.left = 0,
            .top = 0,
            .right = GetSystemMetrics(SM_CXSCREEN),
            .bottom = GetSystemMetrics(SM_CYSCREEN)};
  if (const HMONITOR monitor = MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST)) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
      work = info.rcWork;
    }
  }
  return work;
}

// Intersections of `target` with each monitor work area, kept so the
// covered area can be measured as a union: mirrored or overlapping
// work areas must not count the same pixels twice (a window only 60%
// inside a mirrored pair would otherwise sum to 120% and look fully
// visible, so display-change recovery would never pull it back).
// Fixed capacity, no allocation on a display-change path; work areas
// beyond the cap are ignored, which can only under-count coverage and
// trigger the safe refit, never a false "visible".
constexpr size_t kMaxWorkAreaHits = 64;

struct WorkAreaCoverage {
  RECT target{};
  std::array<RECT, kMaxWorkAreaHits> hits{};
  size_t hitCount = 0;
};

BOOL CALLBACK CollectWorkAreaHits(HMONITOR monitor, HDC /*dc*/, LPRECT /*monitorRect*/,
                                  LPARAM param) {
  auto *coverage = reinterpret_cast<WorkAreaCoverage *>(param);
  MONITORINFO info{};
  info.cbSize = sizeof(info);
  if (GetMonitorInfoW(monitor, &info) == FALSE) {
    return TRUE;
  }
  RECT hit{};
  if (IntersectRect(&hit, &coverage->target, &info.rcWork) != FALSE &&
      coverage->hitCount < kMaxWorkAreaHits) {
    coverage->hits[coverage->hitCount++] = hit;
  }
  return TRUE;
}

// Exact union area of the hits by x-coordinate compression: between
// two adjacent distinct x edges the set of covering rects is
// constant, so merge the y-intervals of the rects spanning that slab.
long long WorkAreaUnionArea(const WorkAreaCoverage &coverage) {
  std::array<LONG, 2 * kMaxWorkAreaHits> xs{};
  size_t xCount = 0;
  for (size_t i = 0; i < coverage.hitCount; ++i) {
    xs[xCount++] = coverage.hits[i].left;
    xs[xCount++] = coverage.hits[i].right;
  }
  std::sort(xs.data(), xs.data() + xCount);
  const size_t uniqueXCount =
      static_cast<size_t>(std::unique(xs.data(), xs.data() + xCount) - xs.data());

  long long total = 0;
  std::array<std::pair<LONG, LONG>, kMaxWorkAreaHits> spans{};
  for (size_t slab = 0; slab + 1 < uniqueXCount; ++slab) {
    size_t spanCount = 0;
    for (size_t i = 0; i < coverage.hitCount; ++i) {
      const RECT &hit = coverage.hits[i];
      if (hit.left <= xs[slab] && hit.right >= xs[slab + 1]) {
        spans[spanCount++] = {hit.top, hit.bottom};
      }
    }
    std::sort(spans.data(), spans.data() + spanCount);
    long long coveredY = 0;
    LONG mergedTop = 0;
    LONG mergedBottom = 0;
    bool merging = false;
    for (size_t i = 0; i < spanCount; ++i) {
      if (!merging || spans[i].first > mergedBottom) {
        if (merging) {
          coveredY += static_cast<long long>(mergedBottom - mergedTop);
        }
        mergedTop = spans[i].first;
        mergedBottom = spans[i].second;
        merging = true;
      } else {
        mergedBottom = std::max(mergedBottom, spans[i].second);
      }
    }
    if (merging) {
      coveredY += static_cast<long long>(mergedBottom - mergedTop);
    }
    total += static_cast<long long>(xs[slab + 1] - xs[slab]) * coveredY;
  }
  return total;
}

// True when at least 99% of rc lies inside the monitor work areas
// (union across monitors, so a popup straddling two monitors counts
// as visible but a mirrored pair never double-counts). Mirrors the
// desktop windows' display-change recovery test; the DLL cannot use
// their ThemeDraw helper.
bool RectMostlyVisibleOnWorkAreas(const RECT &rc) {
  const long long area =
      static_cast<long long>(rc.right - rc.left) * static_cast<long long>(rc.bottom - rc.top);
  if (area <= 0) {
    return false;
  }
  WorkAreaCoverage coverage{};
  coverage.target = rc;
  EnumDisplayMonitors(nullptr, nullptr, CollectWorkAreaHits, reinterpret_cast<LPARAM>(&coverage));
  // Fully (or near-fully, e.g. a taskbar-gap straddle) visible: the
  // user's position is valid, do not touch it. The union of hits is a
  // subset of rc, so it cannot exceed area; the clamp only guards
  // against arithmetic surprises.
  const long long covered = std::min(WorkAreaUnionArea(coverage), area);
  return covered * 100 >= area * 99;
}

// Ask TSF where the given range is rendered on screen.
bool RangeScreenRect(TfEditCookie cookie, ITfContext *context, ITfRange *range,
                     RECT &out) noexcept {
  if (context == nullptr || range == nullptr) {
    return false;
  }
  com::ComPtr<ITfContextView> view;
  if (FAILED(context->GetActiveView(view.put())) || !view) {
    return false;
  }
  BOOL clipped = FALSE;
  if (FAILED(view->GetTextExt(cookie, range, &out, &clipped))) {
    return false;
  }
  return out.bottom > out.top && (out.left != 0 || out.bottom != 0);
}

} // namespace

// MSAA provider for the candidate list: the entries are simple
// children (child IDs 1..N) of the popup, so NotifyWinEvent
// selection events name real elements and the UIA bridge exposes
// List/ListItem with SelectionItem IsSelected. Before this, the
// child IDs in those events pointed at elements that did not exist
// and assistive tech could only read the window title. The provider
// never takes focus: accFocus is empty and selection is reported
// separately, matching the no-activate window.
struct CandidateAccessible final : IAccessible {
  explicit CandidateAccessible(CandidateWindow *owner) noexcept : owner_(owner) {}

  // IUnknown
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override {
    if (object == nullptr) {
      return E_POINTER;
    }
    *object = nullptr;
    if (riid == IID_IUnknown || riid == IID_IDispatch || riid == IID_IAccessible) {
      *object = static_cast<IAccessible *>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }
  ULONG STDMETHODCALLTYPE AddRef() override {
    return static_cast<ULONG>(InterlockedIncrement(&refs_));
  }
  ULONG STDMETHODCALLTYPE Release() override {
    const LONG refs = InterlockedDecrement(&refs_);
    if (refs == 0) {
      delete this;
    }
    return static_cast<ULONG>(refs);
  }

  // IDispatch (IAccessible is a dispinterface; late binding unused)
  HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT *count) override {
    if (count == nullptr) {
      return E_POINTER;
    }
    *count = 0;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT, LCID, ITypeInfo **) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID, LPOLESTR *, UINT, LCID, DISPID *) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE Invoke(DISPID, REFIID, LCID, WORD, DISPPARAMS *, VARIANT *, EXCEPINFO *,
                                   UINT *) override {
    return E_NOTIMPL;
  }

  // IAccessible
  HRESULT STDMETHODCALLTYPE get_accParent(IDispatch **parent) override {
    if (parent == nullptr) {
      return E_POINTER;
    }
    *parent = nullptr;
    // The client object's parent is the window object. Returning
    // S_FALSE/null here left the MSAA-to-UIA proxy with no tree to
    // bridge: UIA saw a bare Pane with zero descendants in CI
    // 51803064260 even though the popup and title were correct.
    const HWND hwnd = owner_->WindowHandle();
    if (hwnd == nullptr) {
      return S_FALSE;
    }
    return AccessibleObjectFromWindow(hwnd, OBJID_WINDOW, IID_IAccessible,
                                      reinterpret_cast<void **>(parent));
  }
  HRESULT STDMETHODCALLTYPE get_accChildCount(long *count) override {
    if (count == nullptr) {
      return E_POINTER;
    }
    *count = static_cast<long>(owner_->GetCandidateCount());
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_accChild(VARIANT child, IDispatch **dispatch) override {
    if (dispatch == nullptr) {
      return E_POINTER;
    }
    *dispatch = nullptr;
    if (!ValidChild(child)) {
      return E_INVALIDARG;
    }
    return S_FALSE; // simple child: the parent answers for it
  }
  HRESULT STDMETHODCALLTYPE get_accName(VARIANT child, BSTR *name) override {
    if (name == nullptr) {
      return E_POINTER;
    }
    *name = nullptr;
    if (IsSelf(child)) {
      *name = SysAllocString(kBaseTitle);
    } else if (ValidChild(child)) {
      const auto index = static_cast<size_t>(child.lVal - 1);
      *name = SysAllocString(LabelFor(index, owner_->GetCandidate(index)).c_str());
    } else {
      return E_INVALIDARG;
    }
    return *name != nullptr ? S_OK : E_OUTOFMEMORY;
  }
  HRESULT STDMETHODCALLTYPE get_accValue(VARIANT, BSTR *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accDescription(VARIANT child, BSTR *description) override {
    if (description == nullptr) {
      return E_POINTER;
    }
    *description = nullptr;
    if (!ValidChild(child)) {
      return S_FALSE;
    }
    const std::wstring text = L"Candidate " + std::to_wstring(child.lVal) + L" of " +
                              std::to_wstring(owner_->GetCandidateCount());
    *description = SysAllocString(text.c_str());
    return *description != nullptr ? S_OK : E_OUTOFMEMORY;
  }
  HRESULT STDMETHODCALLTYPE get_accRole(VARIANT child, VARIANT *role) override {
    if (role == nullptr) {
      return E_POINTER;
    }
    VariantInit(role);
    if (IsSelf(child)) {
      role->vt = VT_I4;
      role->lVal = ROLE_SYSTEM_LIST;
      return S_OK;
    }
    if (ValidChild(child)) {
      role->vt = VT_I4;
      role->lVal = ROLE_SYSTEM_LISTITEM;
      return S_OK;
    }
    return E_INVALIDARG;
  }
  HRESULT STDMETHODCALLTYPE get_accState(VARIANT child, VARIANT *state) override {
    if (state == nullptr) {
      return E_POINTER;
    }
    VariantInit(state);
    if (IsSelf(child)) {
      state->vt = VT_I4;
      state->lVal = owner_->IsVisible() ? 0 : STATE_SYSTEM_INVISIBLE;
      return S_OK;
    }
    if (ValidChild(child)) {
      state->vt = VT_I4;
      state->lVal = STATE_SYSTEM_SELECTABLE |
                    (child.lVal - 1 == owner_->GetSelectedIndex() ? STATE_SYSTEM_SELECTED : 0);
      return S_OK;
    }
    return E_INVALIDARG;
  }
  HRESULT STDMETHODCALLTYPE get_accHelp(VARIANT, BSTR *help) override {
    if (help == nullptr) {
      return E_POINTER;
    }
    *help = nullptr;
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accHelpTopic(BSTR *, VARIANT, long *) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE get_accKeyboardShortcut(VARIANT child, BSTR *shortcut) override {
    if (shortcut == nullptr) {
      return E_POINTER;
    }
    *shortcut = nullptr;
    if (!ValidChild(child)) {
      return S_FALSE;
    }
    *shortcut = SysAllocString(std::to_wstring(child.lVal).c_str());
    return *shortcut != nullptr ? S_OK : E_OUTOFMEMORY;
  }
  HRESULT STDMETHODCALLTYPE get_accFocus(VARIANT *focus) override {
    if (focus == nullptr) {
      return E_POINTER;
    }
    VariantInit(focus); // VT_EMPTY: focus stays in the host app
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE get_accSelection(VARIANT *selection) override {
    if (selection == nullptr) {
      return E_POINTER;
    }
    VariantInit(selection);
    if (owner_->GetCandidateCount() == 0) {
      return S_FALSE;
    }
    selection->vt = VT_I4;
    selection->lVal = owner_->GetSelectedIndex() + 1;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_accDefaultAction(VARIANT child, BSTR *action) override {
    if (action == nullptr) {
      return E_POINTER;
    }
    *action = nullptr;
    if (!ValidChild(child)) {
      return S_FALSE;
    }
    *action = SysAllocString(L"Select");
    return *action != nullptr ? S_OK : E_OUTOFMEMORY;
  }
  HRESULT STDMETHODCALLTYPE accSelect(long flags, VARIANT child) override {
    if (!ValidChild(child)) {
      return E_INVALIDARG;
    }
    if ((flags & SELFLAG_TAKESELECTION) != 0) {
      owner_->SetSelectedIndex(static_cast<int>(child.lVal - 1));
      return S_OK;
    }
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE accLocation(long *left, long *top, long *width, long *height,
                                        VARIANT child) override {
    if (left == nullptr || top == nullptr || width == nullptr || height == nullptr) {
      return E_POINTER;
    }
    RECT rect{};
    if (ValidChild(child)) {
      if (!owner_->EntryScreenRect(static_cast<size_t>(child.lVal - 1), rect)) {
        return S_FALSE;
      }
    } else if (IsSelf(child)) {
      if (!owner_->EntryScreenRect(owner_->GetCandidateCount(), rect)) {
        return S_FALSE;
      }
    } else {
      return E_INVALIDARG;
    }
    *left = rect.left;
    *top = rect.top;
    *width = rect.right - rect.left;
    *height = rect.bottom - rect.top;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE accNavigate(long direction, VARIANT start, VARIANT *end) override {
    if (end == nullptr) {
      return E_POINTER;
    }
    VariantInit(end);
    const long count = static_cast<long>(owner_->GetCandidateCount());
    long target = 0;
    switch (direction) {
    case NAVDIR_FIRSTCHILD:
      target = count > 0 ? 1 : 0;
      break;
    case NAVDIR_LASTCHILD:
      target = count;
      break;
    case NAVDIR_NEXT:
    case NAVDIR_DOWN:
      target = (start.vt == VT_I4 ? start.lVal : 0) + 1;
      break;
    case NAVDIR_PREVIOUS:
    case NAVDIR_UP:
      target = (start.vt == VT_I4 ? start.lVal : count + 1) - 1;
      break;
    default:
      return S_FALSE;
    }
    if (target < 1 || target > count) {
      return S_FALSE;
    }
    end->vt = VT_I4;
    end->lVal = target;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE accHitTest(long x, long y, VARIANT *hit) override {
    if (hit == nullptr) {
      return E_POINTER;
    }
    VariantInit(hit);
    for (size_t i = 0; i < owner_->GetCandidateCount(); ++i) {
      RECT rect{};
      const POINT point{.x = x, .y = y};
      if (owner_->EntryScreenRect(i, rect) && PtInRect(&rect, point)) {
        hit->vt = VT_I4;
        hit->lVal = static_cast<long>(i + 1);
        return S_OK;
      }
    }
    RECT window{};
    const POINT point{.x = x, .y = y};
    if (owner_->EntryScreenRect(owner_->GetCandidateCount(), window) && PtInRect(&window, point)) {
      hit->vt = VT_I4;
      hit->lVal = CHILDID_SELF;
      return S_OK;
    }
    return S_FALSE;
  }
  HRESULT STDMETHODCALLTYPE accDoDefaultAction(VARIANT child) override {
    if (!ValidChild(child)) {
      return E_INVALIDARG;
    }
    owner_->PickEntry(static_cast<size_t>(child.lVal - 1));
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE put_accName(VARIANT, BSTR) override {
    return E_NOTIMPL;
  }
  HRESULT STDMETHODCALLTYPE put_accValue(VARIANT, BSTR) override {
    return E_NOTIMPL;
  }

private:
  static bool IsSelf(const VARIANT &child) noexcept {
    return child.vt == VT_I4 && child.lVal == CHILDID_SELF;
  }
  bool ValidChild(const VARIANT &child) const noexcept {
    return child.vt == VT_I4 && child.lVal >= 1 &&
           child.lVal <= static_cast<long>(owner_->GetCandidateCount());
  }

  CandidateWindow *owner_; // process-wide singleton; outlives us
  volatile LONG refs_ = 1;
};

// Native UIA provider for the candidate list. The MSAA provider above
// answers AccessibleObjectFromWindow correctly (CI 51806804710:
// childCount=2, LIST/LISTITEM roles, selected state), but the
// MSAA-to-UIA proxy still presented a bare Pane with zero descendants
// to AutomationElement.FromHandle, so UIA clients (Narrator, Inspect,
// the CI probe) could not see the entries at all. This provider
// answers UiaRootObjectId directly: root is a List with the Selection
// pattern, entries are ListItems with SelectionItem + Invoke, live
// from the singleton owner on every getter. It never takes focus:
// HasKeyboardFocus/IsKeyboardFocusable are false and GetFocus is
// empty, matching the no-activate window.
struct CandidateUiaProvider final : IRawElementProviderSimple,
                                    IRawElementProviderFragment,
                                    IRawElementProviderFragmentRoot,
                                    ISelectionProvider,
                                    ISelectionItemProvider,
                                    IInvokeProvider {
  CandidateUiaProvider(CandidateWindow *owner, int index) noexcept : owner_(owner), index_(index) {}

  bool IsRoot() const noexcept {
    return index_ < 0;
  }
  bool Valid() const noexcept {
    return IsRoot() || index_ < static_cast<int>(owner_->GetCandidateCount());
  }

  // IUnknown
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **object) override {
    if (object == nullptr) {
      return E_POINTER;
    }
    *object = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(IRawElementProviderSimple)) {
      *object = static_cast<IRawElementProviderSimple *>(this);
    } else if (riid == __uuidof(IRawElementProviderFragment)) {
      *object = static_cast<IRawElementProviderFragment *>(this);
    } else if (riid == __uuidof(IRawElementProviderFragmentRoot) && IsRoot()) {
      *object = static_cast<IRawElementProviderFragmentRoot *>(this);
    } else if (riid == __uuidof(ISelectionProvider) && IsRoot()) {
      *object = static_cast<ISelectionProvider *>(this);
    } else if (riid == __uuidof(ISelectionItemProvider) && !IsRoot()) {
      *object = static_cast<ISelectionItemProvider *>(this);
    } else if (riid == __uuidof(IInvokeProvider) && !IsRoot()) {
      *object = static_cast<IInvokeProvider *>(this);
    } else {
      return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override {
    return static_cast<ULONG>(InterlockedIncrement(&refs_));
  }
  ULONG STDMETHODCALLTYPE Release() override {
    const LONG refs = InterlockedDecrement(&refs_);
    if (refs == 0) {
      delete this;
    }
    return static_cast<ULONG>(refs);
  }

  // IRawElementProviderSimple
  HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = ProviderOptions_ServerSideProvider;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID patternId, IUnknown **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (IsRoot() && patternId == UIA_SelectionPatternId) {
      *value = static_cast<ISelectionProvider *>(this);
    } else if (!IsRoot() && patternId == UIA_SelectionItemPatternId) {
      *value = static_cast<ISelectionItemProvider *>(this);
    } else if (!IsRoot() && patternId == UIA_InvokePatternId) {
      *value = static_cast<IInvokeProvider *>(this);
    } else {
      return S_OK;
    }
    AddRef();
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID propertyId, VARIANT *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    VariantInit(value);
    if (!Valid()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    auto setBool = [value](bool b) {
      value->vt = VT_BOOL;
      value->boolVal = b ? VARIANT_TRUE : VARIANT_FALSE;
    };
    auto setString = [value](const std::wstring &text) -> HRESULT {
      value->vt = VT_BSTR;
      value->bstrVal = SysAllocStringLen(text.data(), static_cast<UINT>(text.size()));
      if (value->bstrVal == nullptr && !text.empty()) {
        value->vt = VT_EMPTY;
        return E_OUTOFMEMORY;
      }
      return S_OK;
    };
    if (propertyId == UIA_ControlTypePropertyId) {
      value->vt = VT_I4;
      value->lVal = IsRoot() ? UIA_ListControlTypeId : UIA_ListItemControlTypeId;
    } else if (propertyId == UIA_NamePropertyId) {
      return setString(IsRoot() ? std::wstring(kBaseTitle)
                                : LabelFor(static_cast<size_t>(index_),
                                           owner_->GetCandidate(static_cast<size_t>(index_))));
    } else if (propertyId == UIA_AutomationIdPropertyId) {
      return setString(IsRoot() ? L"Suborno.CandidateList"
                                : L"Suborno.Candidate." + std::to_wstring(index_ + 1));
    } else if (propertyId == UIA_ClassNamePropertyId) {
      return setString(kClassBaseName);
    } else if (propertyId == UIA_IsControlElementPropertyId ||
               propertyId == UIA_IsContentElementPropertyId ||
               propertyId == UIA_IsEnabledPropertyId) {
      setBool(true);
    } else if (propertyId == UIA_IsOffscreenPropertyId) {
      setBool(!owner_->IsVisible());
    } else if (propertyId == UIA_IsKeyboardFocusablePropertyId ||
               propertyId == UIA_HasKeyboardFocusPropertyId ||
               propertyId == UIA_IsPasswordPropertyId) {
      setBool(false);
    } else if (propertyId == UIA_SelectionItemIsSelectedPropertyId && !IsRoot()) {
      setBool(index_ == owner_->GetSelectedIndex());
    } else if (propertyId == UIA_SelectionCanSelectMultiplePropertyId && IsRoot()) {
      setBool(false);
    } else if (propertyId == UIA_SelectionIsSelectionRequiredPropertyId && IsRoot()) {
      setBool(true);
    } else if (propertyId == UIA_SelectionItemSelectionContainerPropertyId && !IsRoot()) {
      auto *root = new (std::nothrow) CandidateUiaProvider(owner_, -1);
      if (root == nullptr) {
        return E_OUTOFMEMORY;
      }
      value->vt = VT_UNKNOWN;
      value->punkVal = static_cast<IRawElementProviderSimple *>(root);
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (!IsRoot() || owner_->WindowHandle() == nullptr) {
      return S_OK;
    }
    return UiaHostProviderFromHwnd(owner_->WindowHandle(), value);
  }

  // IRawElementProviderFragment
  HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection direction,
                                     IRawElementProviderFragment **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    const int count = static_cast<int>(owner_->GetCandidateCount());
    int target = -2;
    if (IsRoot()) {
      if (direction == NavigateDirection_FirstChild && count > 0) {
        target = 0;
      } else if (direction == NavigateDirection_LastChild && count > 0) {
        target = count - 1;
      }
    } else if (direction == NavigateDirection_Parent) {
      target = -1;
    } else if (direction == NavigateDirection_NextSibling && index_ + 1 < count) {
      target = index_ + 1;
    } else if (direction == NavigateDirection_PreviousSibling && index_ > 0) {
      target = index_ - 1;
    }
    if (target == -2) {
      return S_OK;
    }
    auto *provider = new (std::nothrow) CandidateUiaProvider(owner_, target);
    if (provider == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderFragment *>(provider);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (IsRoot()) {
      return S_OK; // UIA derives the root runtime ID from the HWND
    }
    LONG runtimeId[] = {UiaAppendRuntimeId, index_ + 1};
    SAFEARRAY *array = SafeArrayCreateVector(VT_I4, 0, 2);
    if (array == nullptr) {
      return E_OUTOFMEMORY;
    }
    for (LONG i = 0; i < 2; ++i) {
      if (FAILED(SafeArrayPutElement(array, &i, &runtimeId[i]))) {
        SafeArrayDestroy(array);
        return E_FAIL;
      }
    }
    *value = array;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    RECT rect{};
    const size_t at = IsRoot() ? owner_->GetCandidateCount() : static_cast<size_t>(index_);
    if (!owner_->EntryScreenRect(at, rect)) {
      *value = {};
      return S_OK;
    }
    value->left = rect.left;
    value->top = rect.top;
    value->width = rect.right - rect.left;
    value->height = rect.bottom - rect.top;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE SetFocus() override {
    return S_OK; // focus stays in the host app by design
  }
  HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    if (IsRoot()) {
      *value = static_cast<IRawElementProviderFragmentRoot *>(this);
      AddRef();
      return S_OK;
    }
    auto *root = new (std::nothrow) CandidateUiaProvider(owner_, -1);
    if (root == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderFragmentRoot *>(root);
    return S_OK;
  }

  // IRawElementProviderFragmentRoot
  HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double x, double y,
                                                     IRawElementProviderFragment **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    const POINT point{static_cast<LONG>(x), static_cast<LONG>(y)};
    for (size_t i = 0; i < owner_->GetCandidateCount(); ++i) {
      RECT rect{};
      if (owner_->EntryScreenRect(i, rect) && PtInRect(&rect, point)) {
        auto *provider = new (std::nothrow) CandidateUiaProvider(owner_, static_cast<int>(i));
        if (provider == nullptr) {
          return E_OUTOFMEMORY;
        }
        *value = static_cast<IRawElementProviderFragment *>(provider);
        return S_OK;
      }
    }
    *value = static_cast<IRawElementProviderFragment *>(this);
    AddRef();
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr; // focus stays in the host app
    return S_OK;
  }

  // ISelectionProvider
  HRESULT STDMETHODCALLTYPE GetSelection(SAFEARRAY **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (owner_->GetCandidateCount() == 0) {
      return S_OK;
    }
    auto *selected = new (std::nothrow) CandidateUiaProvider(owner_, owner_->GetSelectedIndex());
    if (selected == nullptr) {
      return E_OUTOFMEMORY;
    }
    SAFEARRAYBOUND bound{1, 0};
    *value = SafeArrayCreate(VT_UNKNOWN, 1, &bound);
    if (*value == nullptr) {
      selected->Release();
      return E_OUTOFMEMORY;
    }
    LONG at = 0;
    IUnknown *unknown = static_cast<IRawElementProviderSimple *>(selected);
    const HRESULT hr = SafeArrayPutElement(*value, &at, unknown);
    selected->Release();
    if (FAILED(hr)) {
      SafeArrayDestroy(*value);
      *value = nullptr;
      return hr;
    }
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_CanSelectMultiple(BOOL *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = FALSE;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_IsSelectionRequired(BOOL *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = TRUE;
    return S_OK;
  }

  // ISelectionItemProvider
  HRESULT STDMETHODCALLTYPE Select() override {
    if (!Valid() || IsRoot()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    owner_->SetSelectedIndex(index_);
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE AddToSelection() override {
    return Select();
  }
  HRESULT STDMETHODCALLTYPE RemoveFromSelection() override {
    return UIA_E_INVALIDOPERATION; // exactly one entry is always selected
  }
  HRESULT STDMETHODCALLTYPE get_IsSelected(BOOL *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = (!IsRoot() && index_ == owner_->GetSelectedIndex()) ? TRUE : FALSE;
    return S_OK;
  }
  HRESULT STDMETHODCALLTYPE get_SelectionContainer(IRawElementProviderSimple **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    auto *root = new (std::nothrow) CandidateUiaProvider(owner_, -1);
    if (root == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderSimple *>(root);
    return S_OK;
  }

  // IInvokeProvider
  HRESULT STDMETHODCALLTYPE Invoke() override {
    if (!Valid() || IsRoot()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    owner_->PickEntry(static_cast<size_t>(index_));
    return S_OK;
  }

private:
  CandidateWindow *owner_; // process-wide singleton; outlives us
  int index_;              // -1 = root list, otherwise entry index
  volatile LONG refs_ = 1;
};

CandidateWindow &CandidateWindow::GetInstance() {
  static CandidateWindow instance;
  return instance;
}

void CandidateWindow::ApplySettings(const suborno::engine::SettingsState &settings) {
  const bool fontChoiceChanged =
      osFont_ != settings.useOsDefaultBanglaFont || largeText_ != settings.largeText;
  theme_ = settings.theme;
  orientation_ = settings.orientation;
  fixedHeight_ = settings.fixedHeight;
  osFont_ = settings.useOsDefaultBanglaFont;
  followPointer_ = settings.followMousePointer;
  enabled_ = settings.showCandidateWindow;
  sliding_ = settings.enableSlidingEffect && !settings.reduceAnimation;
  largeText_ = settings.largeText;
  if (!sliding_ && (animating_ || animPending_)) {
    FinishAnimation(true);
  }

  if (window_ == nullptr) {
    return;
  }
  if (fontChoiceChanged) {
    RebuildFont();
  }
  if (!enabled_) {
    Hide();
  } else if (shown_) {
    LayoutEntries();
    Refresh();
  }
}

BOOL CandidateWindow::Create(HWND parent) {
  if (window_ != nullptr) {
    return TRUE;
  }
  const wchar_t *className = CandidateClass().Acquire(
      kClassBaseName, &CandidateWindow::WindowProcedure,
      CS_HREDRAW | CS_VREDRAW | CS_DROPSHADOW | CS_IME, LoadCursorW(nullptr, IDC_HAND));
  if (className == nullptr) {
    return FALSE;
  }
  classAcquired_ = true;

  // WS_EX_LAYERED only for the show fade (uniform alpha via
  // SetLayeredWindowAttributes, no per-pixel alpha); painting stays
  // ordinary GDI. CS_DROPSHADOW above keeps the card shadow.
  window_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                            className, kBaseTitle, WS_POPUP, 0, 0, popupWidth_, popupHeight_,
                            parent, nullptr, g_dllInstance, this);
  if (window_ == nullptr) {
    CandidateClass().Release();
    classAcquired_ = false;
    return FALSE;
  }
  SetAlpha(255);
  accessible_ = new (std::nothrow) CandidateAccessible(this);
  const UINT dpi = GetDpiForWindow(window_);
  dpi_ = dpi == 0 ? 96 : dpi;
  RebuildFont();
  return TRUE;
}

void CandidateWindow::Destroy() {
  if (accessible_ != nullptr) {
    accessible_->Release();
    accessible_ = nullptr;
  }
  if (window_ != nullptr) {
    KillTimer(window_, kAnimTimerId);
    animating_ = false;
    animPending_ = false;
    DestroyWindow(window_);
    window_ = nullptr;
  }
  if (classAcquired_) {
    // Unregisters the class (last window gone), so nothing stale is
    // left registered if the DLL unloads after this.
    CandidateClass().Release();
    classAcquired_ = false;
  }
  if (font_ != nullptr) {
    DeleteObject(font_);
    font_ = nullptr;
  }
  shown_ = false;
}

namespace {
// Bangla candidate font chain: bundled Noto Sans Bengali first, then the
// Windows built-in Nirmala UI. Checked once per process.
const wchar_t *BanglaCandidateFace() {
  static const wchar_t *face = []() -> const wchar_t * {
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    if (FAILED(StringCchCopyW(lf.lfFaceName, ARRAYSIZE(lf.lfFaceName), L"Noto Sans Bengali"))) {
      return L"Nirmala UI";
    }
    bool found = false;
    HDC dc = GetDC(nullptr);
    if (dc != nullptr) {
      EnumFontFamiliesExW(
          dc, &lf,
          [](const LOGFONTW *, const TEXTMETRICW *, DWORD, LPARAM param) -> int {
            *reinterpret_cast<bool *>(param) = true;
            return 0;
          },
          reinterpret_cast<LPARAM>(&found), 0);
      ReleaseDC(nullptr, dc);
    }
    return found ? L"Noto Sans Bengali" : L"Nirmala UI";
  }();
  return face;
}
} // namespace

void CandidateWindow::RebuildFont() {
  if (font_ != nullptr) {
    DeleteObject(font_);
    font_ = nullptr;
  }
  // 11 pt at the current DPI; Large Text raises it to 14 pt.
  const int height = -MulDiv(largeText_ ? 14 : 11, static_cast<int>(dpi_), 72);
  font_ = CreateFontW(height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                      OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                      DEFAULT_PITCH | FF_DONTCARE, osFont_ ? BanglaCandidateFace() : L"Segoe UI");
}

void CandidateWindow::AdoptDpi(UINT dpi, const RECT *suggested) {
  // No early return when a suggested rect is present, even at an
  // unchanged DPI: ignoring it left the popup straddling the old
  // monitor edge / outside the new work area, sized against the old
  // monitor. The suggested size itself is not used -- the popup size
  // is recomputed from its entries at the new DPI.
  const bool haveSuggested = suggested != nullptr && suggested->right > suggested->left &&
                             suggested->bottom > suggested->top;
  if (dpi != 0 && dpi != dpi_) {
    dpi_ = dpi;
    RebuildFont();
  } else if (!haveSuggested) {
    return;
  }
  if (animating_ || animPending_) {
    FinishAnimation(true);
  }
  if (shown_) {
    LayoutEntries(haveSuggested ? suggested : nullptr);
    Refresh();
  }
}

void CandidateWindow::Refresh() const {
  if (window_ != nullptr) {
    InvalidateRect(window_, nullptr, FALSE);
  }
}

void CandidateWindow::AnnounceSelection() const {
  if (window_ != nullptr && shown_) {
    NotifyWinEvent(EVENT_OBJECT_SELECTION, window_, OBJID_CLIENT, selection_ + 1);
  }
}

void CandidateWindow::SetAlpha(unsigned char alpha) const {
  if (window_ != nullptr) {
    SetLayeredWindowAttributes(window_, 0, alpha, LWA_ALPHA);
  }
}

void CandidateWindow::StartShowAnimation(int targetX, int targetY) {
  animPending_ = false;
  animating_ = true;
  animTargetX_ = targetX;
  animTargetY_ = targetY;
  animStartTick_ = GetTickCount64();
  SetAlpha(kAnimStartAlpha);
  // Slide must not push the popup past the work-area bottom edge
  // (candidate cut off at the screen edge, PC video 2026-12-25).
  const RECT work =
      WorkAreaForRect({targetX, targetY, targetX + popupWidth_, targetY + popupHeight_});
  const int maxY = static_cast<int>(work.bottom) - popupHeight_;
  SetWindowPos(window_, HWND_TOPMOST, targetX, std::min(targetY + Scale(kAnimSlidePx, dpi_), maxY),
               0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
  if (SetTimer(window_, kAnimTimerId, kAnimFrameMs, nullptr) == 0) {
    FinishAnimation(true);
  }
}

void CandidateWindow::StepShowAnimation() {
  if (!animating_) {
    // Fallback timer from Show(): MoveToComposition never supplied a
    // target, so just become fully opaque where we are.
    FinishAnimation(false);
    return;
  }
  const auto elapsed = static_cast<unsigned>(GetTickCount64() - animStartTick_);
  const candidate_anim::Frame frame = candidate_anim::FrameAt(elapsed, Scale(kAnimSlidePx, dpi_));
  if (frame.finished) {
    FinishAnimation(true);
    return;
  }
  SetAlpha(frame.alpha);
  const RECT work = WorkAreaForRect(
      {animTargetX_, animTargetY_, animTargetX_ + popupWidth_, animTargetY_ + popupHeight_});
  const int maxY = static_cast<int>(work.bottom) - popupHeight_;
  SetWindowPos(window_, HWND_TOPMOST, animTargetX_, std::min(animTargetY_ + frame.offsetPx, maxY),
               0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void CandidateWindow::FinishAnimation(bool snapToTarget) {
  if (window_ == nullptr) {
    animating_ = false;
    animPending_ = false;
    return;
  }
  KillTimer(window_, kAnimTimerId);
  const bool wasAnimating = animating_;
  animating_ = false;
  animPending_ = false;
  SetAlpha(255);
  if (snapToTarget && wasAnimating && shown_) {
    SetWindowPos(window_, HWND_TOPMOST, animTargetX_, animTargetY_, 0, 0,
                 SWP_NOSIZE | SWP_NOACTIVATE);
  }
}

void CandidateWindow::Show() {
  if (!enabled_ || entries_.empty()) {
    Hide();
    return;
  }
  if (window_ == nullptr && !Create()) {
    return;
  }
  const bool wasShown = shown_;
  AdoptDpi(GetDpiForWindow(window_));
  LayoutEntries();
  if (candidate_anim::ShouldAnimate(wasShown, sliding_, ClientAreaAnimationEnabled())) {
    // Arm only: the caller anchors us via MoveToComposition() in the
    // same call stack, which starts the slide at the real target.
    // The one-shot fallback timer guarantees full opacity even if no
    // move ever arrives. Never delays typing: no wait, no focus.
    animPending_ = true;
    SetAlpha(kAnimStartAlpha);
    if (SetTimer(window_, kAnimTimerId, kAnimDurationMs, nullptr) == 0) {
      animPending_ = false;
      SetAlpha(255);
    }
  } else if (!wasShown) {
    SetAlpha(255);
  }
  ShowWindow(window_, SW_SHOWNOACTIVATE);
  SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  Refresh();
  shown_ = true;
  NotifyWinEvent(EVENT_OBJECT_SHOW, window_, OBJID_CLIENT, CHILDID_SELF);
  NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, window_, OBJID_CLIENT, CHILDID_SELF);
  // Selection, not focus: keyboard focus never leaves the host app,
  // so claiming EVENT_OBJECT_FOCUS would lie to assistive tech.
  AnnounceSelection();
}

void CandidateWindow::Hide() {
  hover_ = -1;
  if (animating_ || animPending_) {
    FinishAnimation(false);
  }
  if (window_ != nullptr && shown_) {
    ShowWindow(window_, SW_HIDE);
    shown_ = false;
    NotifyWinEvent(EVENT_OBJECT_HIDE, window_, OBJID_CLIENT, CHILDID_SELF);
  }
}

void CandidateWindow::SetCandidates(const std::vector<std::wstring> &candidates) {
  const bool wasShown = shown_;
  entries_.assign(candidates.begin(), candidates.begin() + static_cast<std::ptrdiff_t>(std::min(
                                                               candidates.size(), kMaxEntries)));
  selection_ = 0;
  hover_ = -1;
  if (!enabled_ || entries_.empty()) {
    Hide();
    return;
  }
  if (window_ == nullptr) {
    Create();
  }
  if (window_ != nullptr) {
    // The entries have no child windows, so the list contents ride in
    // the window title where MSAA/UIA clients can read them.
    std::wstring title = std::wstring(kBaseTitle) + L":";
    for (size_t i = 0; i < entries_.size(); ++i) {
      title += L" " + LabelFor(i, entries_[i]);
      if (i + 1 < entries_.size()) {
        title += L",";
      }
    }
    SetWindowTextW(window_, title.c_str());
  }
  if (wasShown && (animating_ || animPending_)) {
    // New candidates while visible: snap, never re-animate per key.
    FinishAnimation(true);
  }
  Show();
  if (wasShown && window_ != nullptr) {
    NotifyWinEvent(EVENT_OBJECT_REORDER, window_, OBJID_CLIENT, CHILDID_SELF);
    AnnounceSelection();
  }
}

void CandidateWindow::ClearCandidates() {
  entries_.clear();
  entryRects_.clear();
  selection_ = 0;
  hover_ = -1;
  if (window_ != nullptr) {
    SetWindowTextW(window_, kBaseTitle);
  }
  Hide();
}

void CandidateWindow::SetSelectedIndex(int index) {
  if (index < 0 || index >= static_cast<int>(entries_.size())) {
    return;
  }
  selection_ = index;
  if (shown_) {
    Refresh();
    AnnounceSelection();
  }
}

std::wstring CandidateWindow::GetCandidate(size_t index) const {
  return index < entries_.size() ? entries_[index] : std::wstring{};
}

bool CandidateWindow::EntryScreenRect(size_t index, RECT &out) const noexcept {
  if (window_ == nullptr) {
    return false;
  }
  RECT windowRect{};
  if (!GetWindowRect(window_, &windowRect)) {
    return false;
  }
  if (index == entries_.size()) {
    out = windowRect; // sentinel: the popup itself (accLocation self)
    return true;
  }
  if (index >= entryRects_.size()) {
    return false;
  }
  const RECT &item = entryRects_[index];
  out = {.left = windowRect.left + item.left,
         .top = windowRect.top + item.top,
         .right = windowRect.left + item.right,
         .bottom = windowRect.top + item.bottom};
  return true;
}

void CandidateWindow::PickEntry(size_t index) {
  const SelectCallback handler = pickHandler_;
  if (handler && index < entries_.size()) {
    handler(index);
  }
}

void CandidateWindow::SelectNext() {
  if (!entries_.empty()) {
    SetSelectedIndex((selection_ + 1) % static_cast<int>(entries_.size()));
  }
}

void CandidateWindow::SelectPrev() {
  if (!entries_.empty()) {
    const int count = static_cast<int>(entries_.size());
    SetSelectedIndex((selection_ - 1 + count) % count);
  }
}

void CandidateWindow::MoveToComposition(TfEditCookie ec, ITfContext *pContext,
                                        ITfComposition *pComposition) {
  if (window_ == nullptr) {
    return;
  }

  RECT anchor{};
  bool anchored = false;

  if (pComposition != nullptr) {
    com::ComPtr<ITfRange> compositionRange;
    if (SUCCEEDED(pComposition->GetRange(compositionRange.put())) && compositionRange) {
      anchored = RangeScreenRect(ec, pContext, compositionRange.get(), anchor);
    }
  }
  if (!anchored && pContext != nullptr) {
    TF_SELECTION selection{};
    ULONG fetched = 0;
    if (SUCCEEDED(pContext->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched))) {
      // The selection hands over an owned range; adopt it so it is
      // released exactly once on every path.
      com::ComPtr<ITfRange> selectionRange = com::ComPtr<ITfRange>::adopt(selection.range);
      if (fetched > 0 && selectionRange) {
        anchored = RangeScreenRect(ec, pContext, selectionRange.get(), anchor);
      }
    }
  }
  if (!anchored) {
    GUITHREADINFO threadInfo{};
    threadInfo.cbSize = sizeof(threadInfo);
    if (GetGUIThreadInfo(0, &threadInfo) && threadInfo.hwndCaret != nullptr) {
      POINT caret{.x = threadInfo.rcCaret.left, .y = threadInfo.rcCaret.bottom};
      ClientToScreen(threadInfo.hwndCaret, &caret);
      anchor = {.left = caret.x, .top = caret.y - 20, .right = caret.x + 2, .bottom = caret.y};
      anchored = true;
    }
  }
  if (!anchored) {
    if (followPointer_) {
      POINT cursor{};
      GetCursorPos(&cursor);
      anchor = {.left = cursor.x, .top = cursor.y, .right = cursor.x + 2, .bottom = cursor.y + 20};
    } else {
      RECT work{.left = 0,
                .top = 0,
                .right = GetSystemMetrics(SM_CXSCREEN),
                .bottom = GetSystemMetrics(SM_CYSCREEN)};
      SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
      anchor = {.left = work.left + 40,
                .top = work.top + 80,
                .right = work.left + 42,
                .bottom = work.top + 100};
    }
  }

  const RECT work = WorkAreaForRect(anchor);
  const int pad = Scale(4, dpi_);
  int x = static_cast<int>(anchor.left) + pad;
  int y = static_cast<int>(anchor.bottom) + pad;
  if (x + popupWidth_ > work.right) {
    x = static_cast<int>(work.right) - popupWidth_ - pad;
  }
  if (y + popupHeight_ > work.bottom) {
    y = static_cast<int>(anchor.top) - popupHeight_ - pad;
  }
  x = std::max(static_cast<int>(work.left), x);
  y = std::max(static_cast<int>(work.top), y);
  if (animPending_) {
    StartShowAnimation(x, y);
    return;
  }
  if (animating_) {
    // Caret moved mid-animation: cancel and snap to the new anchor.
    FinishAnimation(false);
  }
  SetWindowPos(window_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void CandidateWindow::LayoutEntries(const RECT *anchor) {
  if (window_ == nullptr || entries_.empty()) {
    return;
  }
  const HDC measureDc = GetDC(window_);
  if (measureDc == nullptr) {
    return;
  }
  const int rowHeight = Scale(design::kCandidateRowHeight, dpi_);
  const int margin = Scale(design::kSpaceXs, dpi_);
  const int textPad = Scale(design::kSpaceSm, dpi_);
  // Number badge column + gap, then the entry text (painted apart).
  const int numberCol = Scale(20, dpi_) + Scale(design::kSpaceSm, dpi_);
  const size_t count = std::min(entries_.size(), kMaxEntries);

  std::vector<int> labelWidths(count, 0);
  {
    const ScopedSelect fontGuard(measureDc, font_);
    for (size_t i = 0; i < count; ++i) {
      SIZE extent{};
      GetTextExtentPoint32W(measureDc, entries_[i].c_str(), static_cast<int>(entries_[i].size()),
                            &extent);
      labelWidths[i] = static_cast<int>(extent.cx);
    }
  }
  ReleaseDC(window_, measureDc);

  entryRects_.assign(count, RECT{});
  if (orientation_ == suborno::engine::CandidateOrientation::Horizontal) {
    const int gap = Scale(4, dpi_);
    int x = margin;
    for (size_t i = 0; i < count; ++i) {
      const int itemWidth = labelWidths[i] + numberCol + textPad * 2;
      entryRects_[i] = {
          .left = x, .top = margin, .right = x + itemWidth, .bottom = margin + rowHeight};
      x += itemWidth + gap;
    }
    popupWidth_ = std::max(Scale(120, dpi_), x - gap + margin);
    popupHeight_ = rowHeight + margin * 2;
  } else {
    const int minWidth = Scale(168, dpi_);
    int widest = minWidth - numberCol - textPad * 2 - margin * 2;
    for (const int width : labelWidths) {
      widest = std::max(widest, width);
    }
    popupWidth_ = std::max(minWidth, widest + numberCol + textPad * 2 + margin * 2);
    const int rows = fixedHeight_ ? std::max(static_cast<int>(count), 4) : static_cast<int>(count);
    popupHeight_ = rows * rowHeight + margin * 2;
    for (size_t i = 0; i < count; ++i) {
      const int top = margin + static_cast<int>(i) * rowHeight;
      entryRects_[i] = {
          .left = margin, .top = top, .right = popupWidth_ - margin, .bottom = top + rowHeight};
    }
  }

  // A long entry (or a full horizontal row) can exceed the monitor;
  // cap the popup to the work area and let painting ellipsize text.
  // On a DPI change the anchor is the suggested rect, so the cap and
  // the position fit use the new monitor, not the window's old rect.
  RECT windowRect{};
  GetWindowRect(window_, &windowRect);
  const RECT work = WorkAreaForRect((anchor != nullptr) ? *anchor : windowRect);
  const int maxWidth = static_cast<int>(work.right - work.left) - margin * 2;
  if (maxWidth > 0 && popupWidth_ > maxWidth) {
    popupWidth_ = maxWidth;
    for (RECT &rect : entryRects_) {
      rect.right = std::min<LONG>(rect.right, popupWidth_ - margin);
    }
  }
  const int maxHeight = static_cast<int>(work.bottom - work.top) - margin * 2;
  if (maxHeight > 0 && popupHeight_ > maxHeight) {
    popupHeight_ = maxHeight;
    for (RECT &rect : entryRects_) {
      rect.bottom = std::min<LONG>(rect.bottom, popupHeight_ - margin);
    }
  }

  if (anchor != nullptr) {
    // Suggested position + recomputed size, moved fully inside that
    // monitor's work area (size already capped above).
    const int x = std::clamp(
        static_cast<int>(anchor->left), static_cast<int>(work.left),
        std::max(static_cast<int>(work.left), static_cast<int>(work.right) - popupWidth_));
    const int y = std::clamp(
        static_cast<int>(anchor->top), static_cast<int>(work.top),
        std::max(static_cast<int>(work.top), static_cast<int>(work.bottom) - popupHeight_));
    SetWindowPos(window_, HWND_TOPMOST, x, y, popupWidth_, popupHeight_, SWP_NOACTIVATE);
  } else {
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, popupWidth_, popupHeight_,
                 SWP_NOMOVE | SWP_NOACTIVATE);
  }
  const int corner = Scale(design::kRadiusMd, dpi_) * 2; // ellipse diameter
  if (HRGN region = CreateRoundRectRgn(0, 0, popupWidth_ + 1, popupHeight_ + 1, corner, corner)) {
    if (!SetWindowRgn(window_, region, TRUE)) {
      DeleteObject(region); // ownership passes only on success
    }
  }
}

int CandidateWindow::EntryAtPoint(int x, int y) const noexcept {
  const POINT point{.x = x, .y = y};
  for (size_t i = 0; i < entryRects_.size(); ++i) {
    if (PtInRect(&entryRects_[i], point)) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

void CandidateWindow::Paint(HWND hwnd) {
  PAINTSTRUCT paint{};
  const HDC screenDc = BeginPaint(hwnd, &paint);
  RECT client{};
  GetClientRect(hwnd, &client);
  const int width = static_cast<int>(client.right - client.left);
  const int height = static_cast<int>(client.bottom - client.top);

  const DcPtr bufferDc(CreateCompatibleDC(screenDc));
  const GdiPtr bitmap(
      bufferDc ? CreateCompatibleBitmap(screenDc, std::max(1, width), std::max(1, height))
               : nullptr);
  if (!bufferDc || !bitmap) {
    EndPaint(hwnd, &paint);
    return;
  }
  const ScopedSelect bitmapGuard(bufferDc.get(), bitmap.get());

  const ThemePalette &palette = GetThemePalette(theme_);
  if (const GdiPtr background{CreateSolidBrush(palette.cardBg)}) {
    FillRect(bufferDc.get(), &client, static_cast<HBRUSH>(background.get()));
  } else {
    FillRect(bufferDc.get(), &client, GetSysColorBrush(COLOR_WINDOW));
  }

  const int outerCorner = Scale(design::kRadiusMd, dpi_) * 2; // ellipse diameter
  if (const GdiPtr borderPen{CreatePen(PS_SOLID, 1, palette.border)}) {
    const ScopedSelect penGuard(bufferDc.get(), borderPen.get());
    const ScopedSelect brushGuard(bufferDc.get(), GetStockObject(NULL_BRUSH));
    RoundRect(bufferDc.get(), client.left, client.top, client.right, client.bottom, outerCorner,
              outerCorner);
  }

  const int textPad = Scale(design::kSpaceSm, dpi_);
  const int itemCorner = Scale(design::kRadiusSm, dpi_) * 2;
  const int badgeWidth = Scale(20, dpi_);
  const int badgeHeight = Scale(20, dpi_);
  const int numberGap = Scale(design::kSpaceSm, dpi_);
  SetBkMode(bufferDc.get(), TRANSPARENT);
  const ScopedSelect fontGuard(bufferDc.get(), font_);

  const size_t count = std::min(entries_.size(), entryRects_.size());
  for (size_t i = 0; i < count; ++i) {
    const RECT &item = entryRects_[i];
    const bool selected = static_cast<int>(i) == selection_;
    const bool hovered = static_cast<int>(i) == hover_;
    if (selected || hovered) {
      const COLORREF fill = selected ? palette.selectedBg : palette.surfaceHover;
      if (const GdiPtr highlight{CreateSolidBrush(fill)}) {
        const GdiPtr ringPen{selected ? CreatePen(PS_SOLID, 1, palette.focusRing) : nullptr};
        const ScopedSelect penGuard(bufferDc.get(),
                                    ringPen ? ringPen.get() : GetStockObject(NULL_PEN));
        const ScopedSelect brushGuard(bufferDc.get(), highlight.get());
        RoundRect(bufferDc.get(), item.left, item.top, item.right + 1, item.bottom + 1, itemCorner,
                  itemCorner);
      }
    }
    // Number badge at the left (muted chip; on the selected row the
    // chip disappears and the number takes the selected text colour).
    // The chip stays surfaceBg on hover too: textSecondary on the
    // Green theme's surfaceActive measured 3.14:1, below WCAG AA;
    // the hovered row fill already signals hover.
    const int badgeTop = item.top + (static_cast<int>(item.bottom - item.top) - badgeHeight) / 2;
    RECT badge{.left = item.left + textPad,
               .top = badgeTop,
               .right = item.left + textPad + badgeWidth,
               .bottom = badgeTop + badgeHeight};
    if (!selected) {
      if (const GdiPtr chip{CreateSolidBrush(palette.surfaceBg)}) {
        const ScopedSelect penGuard(bufferDc.get(), GetStockObject(NULL_PEN));
        const ScopedSelect brushGuard(bufferDc.get(), chip.get());
        const int chipCorner = Scale(design::kRadiusSm, dpi_) * 2;
        RoundRect(bufferDc.get(), badge.left, badge.top, badge.right + 1, badge.bottom + 1,
                  chipCorner, chipCorner);
      }
    }
    SetTextColor(bufferDc.get(), selected ? palette.selectedText : palette.textSecondary);
    const std::wstring number = std::to_wstring(i + 1);
    DrawTextW(bufferDc.get(), number.c_str(), -1, &badge,
              DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SetTextColor(bufferDc.get(), selected ? palette.selectedText : palette.textPrimary);
    RECT textRect{.left = badge.right + numberGap,
                  .top = item.top,
                  .right = item.right - textPad,
                  .bottom = item.bottom};
    DrawTextW(bufferDc.get(), entries_[i].c_str(), -1, &textRect,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
  }

  BitBlt(screenDc, 0, 0, width, height, bufferDc.get(), 0, 0, SRCCOPY);
  EndPaint(hwnd, &paint);
}

LRESULT CandidateWindow::HandleMessage(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
  switch (message) {
  case WM_PAINT:
    Paint(hwnd);
    return 0;
  case WM_TIMER:
    if (wParam == kAnimTimerId) {
      StepShowAnimation();
      return 0;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
  case WM_GETOBJECT:
    // Compare as DWORD: MSAA senders zero-extend OBJID_CLIENT into
    // the 64-bit lParam, so a signed LPARAM comparison never matches
    // and DefWindowProc answers with the default client object
    // (childCount 0, role CLIENT) instead of this provider. The
    // desktop UIA provider casts the same way for UiaRootObjectId.
    if (static_cast<DWORD>(lParam) == static_cast<DWORD>(OBJID_CLIENT) && accessible_ != nullptr) {
      return LresultFromObject(IID_IAccessible, wParam, accessible_);
    }
    if (static_cast<DWORD>(lParam) == static_cast<DWORD>(UiaRootObjectId)) {
      auto *provider = new (std::nothrow) CandidateUiaProvider(this, -1);
      if (provider == nullptr) {
        return 0;
      }
      const LRESULT result = UiaReturnRawElementProvider(hwnd, wParam, lParam, provider);
      provider->Release();
      return result;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
  case WM_ERASEBKGND:
    return 1;
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_DPICHANGED:
    AdoptDpi(HIWORD(wParam), reinterpret_cast<const RECT *>(lParam));
    return 0;
  case WM_DISPLAYCHANGE: {
    // Monitor unplugged/resolution changed while the list is shown: a
    // popup left lost or clipped outside every work area is refit
    // through the DPI path with its current rect as the anchor
    // (entries re-laid-out, rect clamped into the nearest work area,
    // SWP_NOACTIVATE so typing focus stays in the host application);
    // a still-visible popup is left exactly where the composition
    // anchored it. This window takes no mouse capture and has no
    // drag/pressed state (hover clears on WM_MOUSELEAVE/Hide), so
    // there is no capture state to reset here.
    RECT current{};
    if (shown_ && GetWindowRect(hwnd, &current) && !RectMostlyVisibleOnWorkAreas(current)) {
      AdoptDpi(GetDpiForWindow(hwnd), &current);
    }
    return 0;
  }
  case WM_MOUSEMOVE: {
    const int index =
        EntryAtPoint(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
    if (index != hover_) {
      hover_ = index;
      Refresh();
    }
    TRACKMOUSEEVENT tracking{
        .cbSize = sizeof(tracking), .dwFlags = TME_LEAVE, .hwndTrack = hwnd, .dwHoverTime = 0};
    TrackMouseEvent(&tracking);
    return 0;
  }
  case WM_MOUSELEAVE:
    if (hover_ != -1) {
      hover_ = -1;
      Refresh();
    }
    return 0;
  case WM_LBUTTONUP: {
    const int index =
        EntryAtPoint(static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam)));
    if (index >= 0) {
      PickEntry(static_cast<size_t>(index));
    }
    return 0;
  }
  default:
    return DefWindowProcW(hwnd, message, wParam, lParam);
  }
}

LRESULT CALLBACK CandidateWindow::WindowProcedure(HWND hwnd, UINT message, WPARAM wParam,
                                                  LPARAM lParam) {
  CandidateWindow *self = nullptr;
  if (message == WM_NCCREATE) {
    const auto *create = reinterpret_cast<const CREATESTRUCTW *>(lParam);
    self = static_cast<CandidateWindow *>(create->lpCreateParams);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<CandidateWindow *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  }
  if (self == nullptr) {
    return DefWindowProcW(hwnd, message, wParam, lParam);
  }
  return self->HandleMessage(hwnd, message, wParam, lParam);
}

} // namespace suborno::tsf
