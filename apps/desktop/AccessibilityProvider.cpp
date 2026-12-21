// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "AccessibilityProvider.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <memory>
#include <mutex>
#include <new>
#include <utility>

namespace suborno::app {

namespace {

void WriteProviderTrace(const std::wstring &message) noexcept {
  wchar_t diagnosticPath[MAX_PATH]{};
  const DWORD length = GetEnvironmentVariableW(L"SUBORNO_TSF_DIAGNOSTICS", diagnosticPath,
                                               static_cast<DWORD>(std::size(diagnosticPath)));
  if (length == 0 || length >= std::size(diagnosticPath)) {
    return;
  }

  std::wstring path(diagnosticPath, length);
  const size_t separator = path.find_last_of(L"\\/");
  if (separator == std::wstring::npos) {
    return;
  }
  path.resize(separator + 1);
  path += L"uia-provider.log";

  static std::mutex traceMutex;
  std::lock_guard<std::mutex> lock(traceMutex);
  HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) {
    return;
  }

  std::string line;
  line.reserve(message.size() + 2);
  for (const wchar_t character : message) {
    line.push_back(character >= 0x20 && character <= 0x7E ? static_cast<char>(character) : '?');
  }
  line.append("\r\n");

  DWORD written = 0;
  const DWORD bytes = static_cast<DWORD>(line.size());
  (void)WriteFile(file, line.data(), bytes, &written, nullptr);
  CloseHandle(file);
}

// Minimal ITextRangeProvider over a native Edit HWND. The host provider
// for these Edit children exposes neither TextPattern nor ValuePattern,
// so the fragment provider supplies both (audit requires Text+Value).
class EditTextRangeProvider final : public ITextRangeProvider {
public:
  EditTextRangeProvider(HWND edit, IRawElementProviderSimple *enclosing, int start, int end)
      : edit_(edit), enclosing_(enclosing), start_(start), end_(end) {
    if (enclosing_ != nullptr) {
      enclosing_->AddRef();
    }
  }

  IFACEMETHODIMP QueryInterface(REFIID riid, void **object) override {
    if (object == nullptr) {
      return E_POINTER;
    }
    *object = nullptr;
    if (riid == __uuidof(IUnknown) || riid == __uuidof(ITextRangeProvider)) {
      *object = static_cast<ITextRangeProvider *>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }

  IFACEMETHODIMP_(ULONG) AddRef() override {
    return static_cast<ULONG>(InterlockedIncrement(&references_));
  }

  IFACEMETHODIMP_(ULONG) Release() override {
    const LONG remaining = InterlockedDecrement(&references_);
    if (remaining == 0) {
      delete this;
    }
    return static_cast<ULONG>(remaining);
  }

  IFACEMETHODIMP Clone(ITextRangeProvider **range) override {
    if (range == nullptr) {
      return E_POINTER;
    }
    *range = new (std::nothrow) EditTextRangeProvider(edit_, enclosing_, start_, end_);
    return *range != nullptr ? S_OK : E_OUTOFMEMORY;
  }

  IFACEMETHODIMP Compare(ITextRangeProvider *range, BOOL *same) override {
    if (same == nullptr) {
      return E_POINTER;
    }
    *same = FALSE;
    auto *other = dynamic_cast<EditTextRangeProvider *>(range);
    if (other != nullptr && other->edit_ == edit_ && other->start_ == start_ &&
        other->end_ == end_) {
      *same = TRUE;
    }
    return S_OK;
  }

  IFACEMETHODIMP CompareEndpoints(TextPatternRangeEndpoint endpoint, ITextRangeProvider *target,
                                  TextPatternRangeEndpoint targetEndpoint, int *result) override {
    if (result == nullptr) {
      return E_POINTER;
    }
    auto *other = dynamic_cast<EditTextRangeProvider *>(target);
    if (other == nullptr || other->edit_ != edit_) {
      return E_INVALIDARG;
    }
    const int mine = endpoint == TextPatternRangeEndpoint_Start ? start_ : end_;
    const int theirs =
        targetEndpoint == TextPatternRangeEndpoint_Start ? other->start_ : other->end_;
    *result = mine < theirs ? -1 : (mine > theirs ? 1 : 0);
    return S_OK;
  }

  IFACEMETHODIMP ExpandToEnclosingUnit(TextUnit unit) override {
    if (unit == TextUnit_Document) {
      start_ = 0;
      end_ = TextLength();
    }
    return S_OK;
  }

  IFACEMETHODIMP FindAttribute(TEXTATTRIBUTEID, VARIANT, BOOL,
                               ITextRangeProvider **range) override {
    if (range == nullptr) {
      return E_POINTER;
    }
    *range = nullptr;
    return S_OK;
  }

  IFACEMETHODIMP FindText(BSTR text, BOOL backward, BOOL ignoreCase,
                          ITextRangeProvider **range) override {
    if (range == nullptr) {
      return E_POINTER;
    }
    *range = nullptr;
    if (text == nullptr || SysStringLen(text) == 0) {
      return S_OK;
    }
    std::wstring haystack = Text();
    std::wstring needle(text, SysStringLen(text));
    if (ignoreCase != FALSE) {
      CharLowerBuffW(haystack.data(), static_cast<DWORD>(haystack.size()));
      CharLowerBuffW(needle.data(), static_cast<DWORD>(needle.size()));
    }
    const size_t found = backward != FALSE ? haystack.rfind(needle) : haystack.find(needle);
    if (found == std::wstring::npos) {
      return S_OK;
    }
    *range = new (std::nothrow) EditTextRangeProvider(edit_, enclosing_, static_cast<int>(found),
                                                      static_cast<int>(found + needle.size()));
    return *range != nullptr ? S_OK : E_OUTOFMEMORY;
  }

  IFACEMETHODIMP GetAttributeValue(TEXTATTRIBUTEID, VARIANT *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    VariantInit(value);
    return UiaGetReservedNotSupportedValue(&value->punkVal) == S_OK ? (value->vt = VT_UNKNOWN, S_OK)
                                                                    : E_FAIL;
  }

  IFACEMETHODIMP GetBoundingRectangles(SAFEARRAY **rectangles) override {
    if (rectangles == nullptr) {
      return E_POINTER;
    }
    *rectangles = nullptr;
    RECT bounds{};
    if (!IsWindow(edit_) || !GetWindowRect(edit_, &bounds)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    SAFEARRAYBOUND bound{4, 0};
    *rectangles = SafeArrayCreate(VT_R8, 1, &bound);
    if (*rectangles == nullptr) {
      return E_OUTOFMEMORY;
    }
    double values[4] = {static_cast<double>(bounds.left), static_cast<double>(bounds.top),
                        static_cast<double>(bounds.right - bounds.left),
                        static_cast<double>(bounds.bottom - bounds.top)};
    for (LONG index = 0; index < 4; ++index) {
      (void)SafeArrayPutElement(*rectangles, &index, &values[index]);
    }
    return S_OK;
  }

  IFACEMETHODIMP GetEnclosingElement(IRawElementProviderSimple **element) override {
    if (element == nullptr) {
      return E_POINTER;
    }
    *element = enclosing_;
    if (*element != nullptr) {
      (*element)->AddRef();
    }
    return S_OK;
  }

  IFACEMETHODIMP GetText(int maxLength, BSTR *text) override {
    if (text == nullptr) {
      return E_POINTER;
    }
    *text = nullptr;
    std::wstring all = Text();
    const int begin = std::clamp(start_, 0, static_cast<int>(all.size()));
    const int finish = std::clamp(end_, begin, static_cast<int>(all.size()));
    std::wstring slice =
        all.substr(static_cast<size_t>(begin), static_cast<size_t>(finish - begin));
    if (maxLength >= 0 && static_cast<int>(slice.size()) > maxLength) {
      slice.resize(static_cast<size_t>(maxLength));
    }
    *text = SysAllocStringLen(slice.data(), static_cast<UINT>(slice.size()));
    return *text != nullptr || slice.empty() ? S_OK : E_OUTOFMEMORY;
  }

  IFACEMETHODIMP Move(TextUnit unit, int count, int *moved) override {
    if (moved == nullptr) {
      return E_POINTER;
    }
    *moved = 0;
    if (unit == TextUnit_Character) {
      const int length = TextLength();
      const int next = std::clamp(start_ + count, 0, length);
      *moved = next - start_;
      start_ = end_ = next;
    } else if (unit == TextUnit_Document) {
      start_ = 0;
      end_ = TextLength();
    }
    return S_OK;
  }

  IFACEMETHODIMP MoveEndpointByUnit(TextPatternRangeEndpoint endpoint, TextUnit unit, int count,
                                    int *moved) override {
    if (moved == nullptr) {
      return E_POINTER;
    }
    *moved = 0;
    if (unit == TextUnit_Character) {
      int &target = endpoint == TextPatternRangeEndpoint_Start ? start_ : end_;
      const int next = std::clamp(target + count, 0, TextLength());
      *moved = next - target;
      target = next;
      if (start_ > end_) {
        std::swap(start_, end_);
      }
    } else if (unit == TextUnit_Document) {
      if (endpoint == TextPatternRangeEndpoint_Start) {
        start_ = 0;
      } else {
        end_ = TextLength();
      }
    }
    return S_OK;
  }

  IFACEMETHODIMP MoveEndpointByRange(TextPatternRangeEndpoint endpoint, ITextRangeProvider *target,
                                     TextPatternRangeEndpoint targetEndpoint) override {
    auto *other = dynamic_cast<EditTextRangeProvider *>(target);
    if (other == nullptr || other->edit_ != edit_) {
      return E_INVALIDARG;
    }
    const int value =
        targetEndpoint == TextPatternRangeEndpoint_Start ? other->start_ : other->end_;
    if (endpoint == TextPatternRangeEndpoint_Start) {
      start_ = value;
    } else {
      end_ = value;
    }
    if (start_ > end_) {
      std::swap(start_, end_);
    }
    return S_OK;
  }

  IFACEMETHODIMP Select() override {
    if (!IsWindow(edit_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    ::SetFocus(edit_);
    SendMessageW(edit_, EM_SETSEL, static_cast<WPARAM>(start_), static_cast<LPARAM>(end_));
    return S_OK;
  }

  IFACEMETHODIMP AddToSelection() override {
    return Select();
  }

  IFACEMETHODIMP RemoveFromSelection() override {
    if (!IsWindow(edit_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    SendMessageW(edit_, EM_SETSEL, static_cast<WPARAM>(end_), static_cast<LPARAM>(end_));
    return S_OK;
  }

  IFACEMETHODIMP ScrollIntoView(BOOL) override {
    if (!IsWindow(edit_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    SendMessageW(edit_, EM_SCROLLCARET, 0, 0);
    return S_OK;
  }

  IFACEMETHODIMP GetChildren(SAFEARRAY **children) override {
    if (children == nullptr) {
      return E_POINTER;
    }
    SAFEARRAYBOUND bound{0, 0};
    *children = SafeArrayCreate(VT_UNKNOWN, 1, &bound);
    return *children != nullptr ? S_OK : E_OUTOFMEMORY;
  }

private:
  ~EditTextRangeProvider() {
    if (enclosing_ != nullptr) {
      enclosing_->Release();
    }
  }

  int TextLength() const {
    return IsWindow(edit_) ? std::max(GetWindowTextLengthW(edit_), 0) : 0;
  }

  std::wstring Text() const {
    if (!IsWindow(edit_)) {
      return {};
    }
    const int length = GetWindowTextLengthW(edit_);
    std::wstring text(static_cast<size_t>(std::max(length, 0)) + 1, L'\0');
    const int copied = GetWindowTextW(edit_, text.data(), static_cast<int>(text.size()));
    text.resize(static_cast<size_t>(std::max(copied, 0)));
    return text;
  }

  HWND edit_ = nullptr;
  IRawElementProviderSimple *enclosing_ = nullptr;
  int start_ = 0;
  int end_ = 0;
  LONG references_ = 1;
};

class WindowAutomationProvider final : public IRawElementProviderSimple,
                                       public IRawElementProviderFragment,
                                       public IRawElementProviderFragmentRoot,
                                       public IInvokeProvider,
                                       public IToggleProvider,
                                       public ISelectionItemProvider,
                                       public IExpandCollapseProvider,
                                       public IRangeValueProvider,
                                       public IValueProvider,
                                       public ITextProvider,
                                       public IRawElementProviderHwndOverride {
public:
  WindowAutomationProvider(HWND hwnd, std::wstring windowName,
                           std::shared_ptr<const AccessibilityElementSource> source,
                           std::shared_ptr<const std::vector<AccessibilityElement>> elements,
                           int elementIndex, int elementId = 0) noexcept
      : hwnd_(hwnd), windowName_(std::move(windowName)), source_(std::move(source)),
        cache_(std::move(elements)), elementIndex_(elementIndex), elementId_(elementId) {}

  IFACEMETHODIMP QueryInterface(REFIID riid, void **object) override {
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
    } else if (riid == __uuidof(IInvokeProvider) && CanInvoke()) {
      *object = static_cast<IInvokeProvider *>(this);
    } else if (riid == __uuidof(IToggleProvider) && CanToggle()) {
      *object = static_cast<IToggleProvider *>(this);
    } else if (riid == __uuidof(ISelectionItemProvider) && CanSelect()) {
      *object = static_cast<ISelectionItemProvider *>(this);
    } else if (riid == __uuidof(IExpandCollapseProvider) && CanExpandCollapse()) {
      *object = static_cast<IExpandCollapseProvider *>(this);
    } else if (riid == __uuidof(IRangeValueProvider) && CanRangeValue()) {
      *object = static_cast<IRangeValueProvider *>(this);
    } else if (riid == __uuidof(IValueProvider) && CanValue()) {
      *object = static_cast<IValueProvider *>(this);
    } else if (riid == __uuidof(ITextProvider) && CanValue()) {
      *object = static_cast<ITextProvider *>(this);
    } else if (riid == __uuidof(IRawElementProviderHwndOverride) && IsRoot()) {
      *object = static_cast<IRawElementProviderHwndOverride *>(this);
    } else {
      return E_NOINTERFACE;
    }

    AddRef();
    return S_OK;
  }

  IFACEMETHODIMP_(ULONG) AddRef() override {
    return static_cast<ULONG>(InterlockedIncrement(&references_));
  }

  IFACEMETHODIMP_(ULONG) Release() override {
    const LONG remaining = InterlockedDecrement(&references_);
    if (remaining == 0) {
      delete this;
    }
    return static_cast<ULONG>(remaining);
  }

  IFACEMETHODIMP get_ProviderOptions(ProviderOptions *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = ProviderOptions_ServerSideProvider;
    if (IsHwndOverrideElement()) {
      *value = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider |
                                            ProviderOptions_OverrideProvider);
    }
    return S_OK;
  }

  IFACEMETHODIMP GetPatternProvider(PATTERNID patternId, IUnknown **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;

    // HWND override providers must explicitly forward native control patterns
    // from the corresponding host provider. Returning NULL here suppresses
    // native Edit/Text/Value patterns even though the host provider is exposed.
    const AccessibilityElement *element = Element();
    if (element != nullptr && element->hwnd != nullptr) {
      IRawElementProviderSimple *hostProvider = nullptr;
      const HRESULT hostResult = get_HostRawElementProvider(&hostProvider);
      if (FAILED(hostResult)) {
        std::wstring message = L"GetPatternProvider host HRESULT=";
        message += std::to_wstring(static_cast<unsigned long>(hostResult));
        message += L" element=";
        message += std::to_wstring(element->id);
        message += L" pattern=";
        message += std::to_wstring(patternId);
        WriteProviderTrace(message);
        return hostResult;
      }
      if (hostProvider == nullptr) {
        std::wstring message = L"GetPatternProvider host=NULL element=";
        message += std::to_wstring(element->id);
        message += L" pattern=";
        message += std::to_wstring(patternId);
        WriteProviderTrace(message);
        return S_OK;
      }

      IUnknown *hostPattern = nullptr;
      const HRESULT patternResult = hostProvider->GetPatternProvider(patternId, &hostPattern);
      hostProvider->Release();

      HRESULT interfaceResult = S_FALSE;
      if (hostPattern != nullptr && patternId == UIA_TextPatternId) {
        ITextProvider *textProvider = nullptr;
        interfaceResult = hostPattern->QueryInterface(__uuidof(ITextProvider),
                                                      reinterpret_cast<void **>(&textProvider));
        if (textProvider != nullptr) {
          textProvider->Release();
        }
      } else if (hostPattern != nullptr && patternId == UIA_ValuePatternId) {
        IValueProvider *valueProvider = nullptr;
        interfaceResult = hostPattern->QueryInterface(__uuidof(IValueProvider),
                                                      reinterpret_cast<void **>(&valueProvider));
        if (valueProvider != nullptr) {
          valueProvider->Release();
        }
      }

      DWORD ownerPid = 0;
      const DWORD ownerTid = GetWindowThreadProcessId(element->hwnd, &ownerPid);
      wchar_t className[128]{};
      (void)GetClassNameW(element->hwnd, className, static_cast<int>(std::size(className)));
      std::wstring message = L"GetPatternProvider";
      message += L" process=";
      message += std::to_wstring(GetCurrentProcessId());
      message += L" thread=";
      message += std::to_wstring(GetCurrentThreadId());
      message += L" hwnd=";
      message += std::to_wstring(reinterpret_cast<ULONG_PTR>(element->hwnd));
      message += L" ownerPid=";
      message += std::to_wstring(ownerPid);
      message += L" ownerTid=";
      message += std::to_wstring(ownerTid);
      message += L" class=";
      message += className;
      message += L" element=";
      message += std::to_wstring(element->id);
      message += L" pattern=";
      message += std::to_wstring(patternId);
      message += L" hostHr=";
      message += std::to_wstring(static_cast<unsigned long>(hostResult));
      message += L" patternHr=";
      message += std::to_wstring(static_cast<unsigned long>(patternResult));
      message += L" hostPattern=";
      message += hostPattern != nullptr ? L"1" : L"0";
      message += L" qiHr=";
      message += std::to_wstring(static_cast<unsigned long>(interfaceResult));
      WriteProviderTrace(message);

      if (FAILED(patternResult)) {
        return patternResult;
      }
      if (hostPattern != nullptr) {
        *value = hostPattern;
      } else if (patternId == UIA_TextPatternId && CanValue()) {
        *value = static_cast<ITextProvider *>(this);
        AddRef();
      } else if (patternId == UIA_ValuePatternId && CanValue()) {
        // The native Edit host provider does not expose ValuePattern for
        // these controls; supply it from the HWND text so screen readers
        // can read (and, when editable, set) the value.
        *value = static_cast<IValueProvider *>(this);
        AddRef();
      }
      return S_OK;
    }

    if (CanInvoke() && patternId == UIA_InvokePatternId) {
      *value = static_cast<IInvokeProvider *>(this);
      AddRef();
    } else if (CanToggle() && patternId == UIA_TogglePatternId) {
      *value = static_cast<IToggleProvider *>(this);
      AddRef();
    } else if (CanSelect() && patternId == UIA_SelectionItemPatternId) {
      *value = static_cast<ISelectionItemProvider *>(this);
      AddRef();
    } else if (CanExpandCollapse() && patternId == UIA_ExpandCollapsePatternId) {
      *value = static_cast<IExpandCollapseProvider *>(this);
      AddRef();
    } else if (CanRangeValue() && patternId == UIA_RangeValuePatternId) {
      *value = static_cast<IRangeValueProvider *>(this);
      AddRef();
    }
    return S_OK;
  }

  IFACEMETHODIMP GetPropertyValue(PROPERTYID propertyId, VARIANT *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    VariantInit(value);

    const AccessibilityElement *element = Element();
    if (element != nullptr && element->hwnd != nullptr) {
      // This is a window-based child in a custom fragment. Supply the logical
      // identity and relationships; the native HWND host provider supplies
      // its remaining standard window/control properties and control patterns.
      if (propertyId == UIA_ControlTypePropertyId) {
        value->vt = VT_I4;
        value->lVal = element->controlType;
      } else if (propertyId == UIA_NamePropertyId && !element->name.empty()) {
        value->vt = VT_BSTR;
        value->bstrVal =
            SysAllocStringLen(element->name.data(), static_cast<UINT>(element->name.size()));
        if (value->bstrVal == nullptr) {
          value->vt = VT_EMPTY;
          return E_OUTOFMEMORY;
        }
      } else if (propertyId == UIA_AutomationIdPropertyId) {
        const std::wstring id = L"Suborno.Control." +
                                std::to_wstring(element->id != 0 ? element->id : elementIndex_ + 1);
        value->vt = VT_BSTR;
        value->bstrVal = SysAllocStringLen(id.data(), static_cast<UINT>(id.size()));
        if (value->bstrVal == nullptr) {
          value->vt = VT_EMPTY;
          return E_OUTOFMEMORY;
        }
      } else if (propertyId == UIA_IsControlElementPropertyId ||
                 propertyId == UIA_IsContentElementPropertyId) {
        value->vt = VT_BOOL;
        value->boolVal = VARIANT_TRUE;
      } else if (propertyId == UIA_LabeledByPropertyId && element->labeledById != 0) {
        const auto *elements = Elements();
        const auto label = std::find_if(
            elements->begin(), elements->end(), [element](const AccessibilityElement &candidate) {
              return candidate.id == element->labeledById && candidate.hwnd != nullptr;
            });
        if (label != elements->end()) {
          const int labelIndex = static_cast<int>(std::distance(elements->begin(), label));
          auto *labelProvider = new (std::nothrow)
              WindowAutomationProvider(hwnd_, windowName_, source_, cache_, labelIndex, label->id);
          if (labelProvider == nullptr) {
            return E_OUTOFMEMORY;
          }
          value->vt = VT_UNKNOWN;
          value->punkVal = static_cast<IRawElementProviderSimple *>(labelProvider);
        }
      }
      return S_OK;
    }

    if (propertyId == UIA_ControlTypePropertyId) {
      value->vt = VT_I4;
      value->lVal = IsRoot() ? UIA_WindowControlTypeId
                             : (element ? element->controlType : UIA_CustomControlTypeId);
    } else if (propertyId == UIA_NamePropertyId) {
      value->vt = VT_BSTR;
      const std::wstring &name = IsRoot() || element == nullptr ? windowName_ : element->name;
      value->bstrVal = SysAllocStringLen(name.data(), static_cast<UINT>(name.size()));
      if (value->bstrVal == nullptr && !name.empty()) {
        value->vt = VT_EMPTY;
        return E_OUTOFMEMORY;
      }
    } else if (propertyId == UIA_AutomationIdPropertyId) {
      value->vt = VT_BSTR;
      const int controlId =
          element != nullptr && element->id != 0 ? element->id : elementIndex_ + 1;
      const std::wstring id =
          IsRoot() ? L"Suborno.Window" : L"Suborno.Control." + std::to_wstring(controlId);
      value->bstrVal = SysAllocStringLen(id.data(), static_cast<UINT>(id.size()));
      if (value->bstrVal == nullptr) {
        value->vt = VT_EMPTY;
        return E_OUTOFMEMORY;
      }
    } else if (propertyId == UIA_ClassNamePropertyId) {
      value->vt = VT_BSTR;
      const wchar_t *className = IsRoot() ? L"SubornoCustomWindow" : L"SubornoVirtualControl";
      value->bstrVal = SysAllocString(className);
      if (value->bstrVal == nullptr) {
        value->vt = VT_EMPTY;
        return E_OUTOFMEMORY;
      }
    } else if (propertyId == UIA_IsControlElementPropertyId ||
               propertyId == UIA_IsContentElementPropertyId) {
      value->vt = VT_BOOL;
      value->boolVal = VARIANT_TRUE;
    } else if (propertyId == UIA_IsEnabledPropertyId) {
      value->vt = VT_BOOL;
      value->boolVal = IsWindowEnabled(hwnd_) && (element == nullptr || element->enabled)
                           ? VARIANT_TRUE
                           : VARIANT_FALSE;
    } else if (propertyId == UIA_IsOffscreenPropertyId) {
      value->vt = VT_BOOL;
      value->boolVal = IsWindowVisible(hwnd_) ? VARIANT_FALSE : VARIANT_TRUE;
    } else if (propertyId == UIA_IsKeyboardFocusablePropertyId) {
      // True only where the producer's window really implements a Tab
      // order for the control (BUG-008); false elsewhere, honestly.
      value->vt = VT_BOOL;
      value->boolVal =
          element != nullptr && element->keyboardFocusable ? VARIANT_TRUE : VARIANT_FALSE;
    } else if (propertyId == UIA_HasKeyboardFocusPropertyId) {
      value->vt = VT_BOOL;
      // Virtual controls report focus only while the host window holds
      // it; native child controls (element->hwnd) hold focus themselves.
      value->boolVal = element != nullptr && element->hasKeyboardFocus &&
                               (::GetFocus() == hwnd_ ||
                                (element->hwnd != nullptr && ::GetFocus() == element->hwnd))
                           ? VARIANT_TRUE
                           : VARIANT_FALSE;
    } else if (propertyId == UIA_ToggleToggleStatePropertyId && CanToggle()) {
      value->vt = VT_I4;
      value->lVal = element->toggleState ? ToggleState_On : ToggleState_Off;
    } else if (propertyId == UIA_SelectionItemIsSelectedPropertyId && CanSelect()) {
      value->vt = VT_BOOL;
      value->boolVal = element->isSelected ? VARIANT_TRUE : VARIANT_FALSE;
    } else if (propertyId == UIA_ExpandCollapseExpandCollapseStatePropertyId &&
               CanExpandCollapse()) {
      value->vt = VT_I4;
      value->lVal = element->expandState;
    } else if (propertyId == UIA_RangeValueValuePropertyId && CanRangeValue()) {
      value->vt = VT_R8;
      value->dblVal = element->rangeValue;
    } else if (propertyId == UIA_RangeValueMinimumPropertyId && CanRangeValue()) {
      value->vt = VT_R8;
      value->dblVal = element->rangeMinimum;
    } else if (propertyId == UIA_RangeValueMaximumPropertyId && CanRangeValue()) {
      value->vt = VT_R8;
      value->dblVal = element->rangeMaximum;
    } else if (propertyId == UIA_RangeValueSmallChangePropertyId && CanRangeValue()) {
      value->vt = VT_R8;
      value->dblVal = element->rangeSmallChange;
    } else if (propertyId == UIA_RangeValueLargeChangePropertyId && CanRangeValue()) {
      value->vt = VT_R8;
      value->dblVal = element->rangeLargeChange;
    } else if (propertyId == UIA_RangeValueIsReadOnlyPropertyId && CanRangeValue()) {
      value->vt = VT_BOOL;
      value->boolVal = VARIANT_FALSE;
    }
    return S_OK;
  }

  IFACEMETHODIMP get_HostRawElementProvider(IRawElementProviderSimple **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;

    // The fragment root is hosted by hwnd_. Each HWND-backed fragment child
    // is an override provider paired with that child's native host provider.
    HWND hostWindow = hwnd_;
    if (!IsRoot()) {
      const AccessibilityElement *element = Element();
      hostWindow = element != nullptr ? element->hwnd : nullptr;
    }
    if (hostWindow == nullptr || !IsWindow(hostWindow)) {
      return S_OK;
    }
    const HRESULT hostResult = UiaHostProviderFromHwnd(hostWindow, value);
    if (!IsRoot()) {
      const AccessibilityElement *element = Element();
      DWORD ownerPid = 0;
      const DWORD ownerTid = GetWindowThreadProcessId(hostWindow, &ownerPid);
      wchar_t className[128]{};
      (void)GetClassNameW(hostWindow, className, static_cast<int>(std::size(className)));
      std::wstring message = L"GetHostRawElementProvider";
      message += L" process=";
      message += std::to_wstring(GetCurrentProcessId());
      message += L" thread=";
      message += std::to_wstring(GetCurrentThreadId());
      message += L" hwnd=";
      message += std::to_wstring(reinterpret_cast<ULONG_PTR>(hostWindow));
      message += L" ownerPid=";
      message += std::to_wstring(ownerPid);
      message += L" ownerTid=";
      message += std::to_wstring(ownerTid);
      message += L" class=";
      message += className;
      message += L" element=";
      message += std::to_wstring(element != nullptr ? element->id : 0);
      message += L" hr=";
      message += std::to_wstring(static_cast<unsigned long>(hostResult));
      message += L" host=";
      message += *value != nullptr ? L"1" : L"0";
      WriteProviderTrace(message);
    }
    return hostResult;
  }

  IFACEMETHODIMP Navigate(NavigateDirection direction,
                          IRawElementProviderFragment **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (!IsWindow(hwnd_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }

    if (IsRoot()) {
      if (direction == NavigateDirection_FirstChild || direction == NavigateDirection_LastChild) {
        const int index =
            direction == NavigateDirection_FirstChild ? FirstElementIndex() : LastElementIndex();
        return index >= 0 ? CreateElement(index, value) : S_OK;
      }
      return S_OK;
    }

    if (direction == NavigateDirection_Parent) {
      return CreateRoot(value);
    }
    if (direction == NavigateDirection_PreviousSibling) {
      const int index = PreviousElementIndex();
      return index >= 0 ? CreateElement(index, value) : S_OK;
    }
    if (direction == NavigateDirection_NextSibling) {
      const int index = NextElementIndex();
      return index >= 0 ? CreateElement(index, value) : S_OK;
    }
    return S_OK;
  }

  IFACEMETHODIMP GetRuntimeId(SAFEARRAY **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (IsRoot()) {
      return S_OK;
    }

    const AccessibilityElement *element = Element();
    const LONG stableId = element != nullptr && element->id != 0 ? element->id : elementIndex_ + 1;
    LONG runtimeId[] = {UiaAppendRuntimeId, stableId};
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

  IFACEMETHODIMP get_BoundingRectangle(UiaRect *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    if (!IsWindow(hwnd_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }

    RECT bounds{};
    if (IsRoot()) {
      if (!GetWindowRect(hwnd_, &bounds)) {
        return HRESULT_FROM_WIN32(GetLastError());
      }
    } else {
      const AccessibilityElement *element = Element();
      if (element == nullptr) {
        return UIA_E_ELEMENTNOTAVAILABLE;
      }
      if (element->hwnd != nullptr) {
        if (!IsWindow(element->hwnd) || !GetWindowRect(element->hwnd, &bounds)) {
          return UIA_E_ELEMENTNOTAVAILABLE;
        }
      } else {
        bounds = element->bounds;
        MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT *>(&bounds), 2);
      }
    }

    value->left = static_cast<double>(bounds.left);
    value->top = static_cast<double>(bounds.top);
    value->width = static_cast<double>(bounds.right - bounds.left);
    value->height = static_cast<double>(bounds.bottom - bounds.top);
    return S_OK;
  }

  IFACEMETHODIMP GetEmbeddedFragmentRoots(SAFEARRAY **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    // Native child HWNDs remain in the default host fragment; this custom
    // fragment contains only virtual owner-drawn controls.
    *value = nullptr;
    return S_OK;
  }

  IFACEMETHODIMP SetFocus() override {
    const AccessibilityElement *element = Element();
    if (element != nullptr && element->hwnd != nullptr && IsWindow(element->hwnd)) {
      ::SetFocus(element->hwnd);
      return ::GetFocus() == element->hwnd ? S_OK : UIA_E_INVALIDOPERATION;
    }
    if (element != nullptr && element->keyboardFocusable && IsWindow(hwnd_)) {
      // Virtual control: the window owns the focus model, so ask it to
      // move its virtual focus to this element (BUG-008).
      ::SetFocus(hwnd_);
      return PostMessageW(hwnd_, kAccessibilitySetFocusMessage, static_cast<WPARAM>(element->id), 0)
                 ? S_OK
                 : UIA_E_INVALIDOPERATION;
    }
    return UIA_E_INVALIDOPERATION;
  }

  IFACEMETHODIMP get_FragmentRoot(IRawElementProviderFragmentRoot **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (IsRoot()) {
      *value = static_cast<IRawElementProviderFragmentRoot *>(this);
      AddRef();
      return S_OK;
    }
    return CreateRoot(value);
  }

  IFACEMETHODIMP ElementProviderFromPoint(double x, double y,
                                          IRawElementProviderFragment **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (!IsRoot() || !IsWindow(hwnd_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }

    const POINT screenPoint{static_cast<LONG>(x), static_cast<LONG>(y)};
    POINT clientPoint = screenPoint;
    if (!ScreenToClient(hwnd_, &clientPoint)) {
      return HRESULT_FROM_WIN32(GetLastError());
    }

    const auto *elements = Elements();
    for (size_t i = 0; i < elements->size(); ++i) {
      const AccessibilityElement &element = (*elements)[i];
      if (element.hwnd != nullptr) {
        RECT childBounds{};
        if (IsWindow(element.hwnd) && GetWindowRect(element.hwnd, &childBounds) &&
            PtInRect(&childBounds, screenPoint)) {
          return CreateElement(static_cast<int>(i), value);
        }
      } else if (PtInRect(&element.bounds, clientPoint)) {
        return CreateElement(static_cast<int>(i), value);
      }
    }
    return S_OK;
  }

  IFACEMETHODIMP GetFocus(IRawElementProviderFragment **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (!IsRoot()) {
      return S_OK;
    }

    const HWND focused = ::GetFocus();
    if (focused == nullptr) {
      return S_OK;
    }
    const auto *elements = Elements();
    if (focused == hwnd_) {
      // Virtual keyboard focus inside this window (BUG-008).
      for (size_t i = 0; i < elements->size(); ++i) {
        if ((*elements)[i].hasKeyboardFocus) {
          return CreateElement(static_cast<int>(i), value);
        }
      }
    }
    for (size_t i = 0; i < elements->size(); ++i) {
      const HWND child = (*elements)[i].hwnd;
      if (child != nullptr && (focused == child || IsChild(child, focused))) {
        return CreateElement(static_cast<int>(i), value);
      }
    }
    return S_OK;
  }

  IFACEMETHODIMP GetOverrideProviderForHwnd(HWND childHwnd,
                                            IRawElementProviderSimple **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (!IsRoot() || !IsWindow(hwnd_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (childHwnd == nullptr || !IsWindow(childHwnd)) {
      return S_OK;
    }

    const auto *elements = Elements();
    for (size_t i = 0; i < elements->size(); ++i) {
      if ((*elements)[i].hwnd == childHwnd) {
        auto *provider = new (std::nothrow) WindowAutomationProvider(
            hwnd_, windowName_, source_, cache_, static_cast<int>(i), (*elements)[i].id);
        if (provider == nullptr) {
          return E_OUTOFMEMORY;
        }
        *value = static_cast<IRawElementProviderSimple *>(provider);
        return S_OK;
      }
    }
    return S_OK;
  }

  IFACEMETHODIMP Invoke() override {
    if (!CanInvoke()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    return ClickElementCenter();
  }

  IFACEMETHODIMP Toggle() override {
    if (!CanToggle()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    const ToggleState oldState = Element()->toggleState ? ToggleState_On : ToggleState_Off;
    const HRESULT result = ClickElementCenter();
    if (SUCCEEDED(result)) {
      RaisePropertyChanged(
          UIA_ToggleToggleStatePropertyId, static_cast<long>(oldState),
          static_cast<long>(oldState == ToggleState_On ? ToggleState_Off : ToggleState_On));
    }
    return result;
  }

  IFACEMETHODIMP get_ToggleState(ToggleState *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    if (!CanToggle()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    *value = Element()->toggleState ? ToggleState_On : ToggleState_Off;
    return S_OK;
  }

  IFACEMETHODIMP Select() override {
    if (!CanSelect()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    if (Element()->isSelected) {
      return S_OK;
    }
    const HRESULT result = ClickElementCenter();
    if (SUCCEEDED(result)) {
      RaisePropertyChanged(UIA_SelectionItemIsSelectedPropertyId, false, true);
    }
    return result;
  }

  IFACEMETHODIMP AddToSelection() override {
    // These are single-selection controls (tabs, radio pills, radio menu
    // items), so adding to the selection is the same as selecting.
    return Select();
  }

  IFACEMETHODIMP RemoveFromSelection() override {
    if (!CanSelect()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    // A single-selection control cannot be left with no selection.
    return Element()->isSelected ? UIA_E_INVALIDOPERATION : S_OK;
  }

  IFACEMETHODIMP get_IsSelected(BOOL *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    if (!CanSelect()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    *value = Element()->isSelected ? TRUE : FALSE;
    return S_OK;
  }

  IFACEMETHODIMP get_SelectionContainer(IRawElementProviderSimple **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (!CanSelect()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    IRawElementProviderFragment *root = nullptr;
    const HRESULT result = CreateRoot(&root);
    if (FAILED(result)) {
      return result;
    }
    // IRawElementProviderFragment and IRawElementProviderSimple both derive
    // directly from IUnknown, so the container must be obtained through
    // QueryInterface rather than a static_cast between sibling interfaces.
    const HRESULT queryResult =
        root->QueryInterface(__uuidof(IRawElementProviderSimple), reinterpret_cast<void **>(value));
    root->Release();
    return queryResult;
  }

  IFACEMETHODIMP Expand() override {
    if (!CanExpandCollapse()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    if (Element()->expandState == ExpandCollapseState_Expanded) {
      return S_OK;
    }
    const ExpandCollapseState oldState = Element()->expandState;
    const HRESULT result = ClickElementCenter();
    if (SUCCEEDED(result)) {
      RaisePropertyChanged(UIA_ExpandCollapseExpandCollapseStatePropertyId,
                           static_cast<long>(oldState),
                           static_cast<long>(ExpandCollapseState_Expanded));
    }
    return result;
  }

  IFACEMETHODIMP Collapse() override {
    if (!CanExpandCollapse()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    if (Element()->expandState == ExpandCollapseState_Collapsed) {
      return S_OK;
    }
    const ExpandCollapseState oldState = Element()->expandState;
    const HRESULT result = ClickElementCenter();
    if (SUCCEEDED(result)) {
      RaisePropertyChanged(UIA_ExpandCollapseExpandCollapseStatePropertyId,
                           static_cast<long>(oldState),
                           static_cast<long>(ExpandCollapseState_Collapsed));
    }
    return result;
  }

  IFACEMETHODIMP get_ExpandCollapseState(ExpandCollapseState *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    if (!CanExpandCollapse()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    *value = Element()->expandState;
    return S_OK;
  }

  IFACEMETHODIMP SetValue(double value) override {
    if (!CanRangeValue()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    const AccessibilityElement *element = Element();
    const double clamped = std::clamp(value, element->rangeMinimum, element->rangeMaximum);
    const double span = element->rangeMaximum - element->rangeMinimum;
    const double fraction = span > 0.0 ? (clamped - element->rangeMinimum) / span : 0.0;
    const int width = std::max(1L, element->bounds.right - element->bounds.left);
    // Round, do not truncate: truncation made e.g. SetValue(99) land on 98
    // for a 112px, 10..100 slider. The offset may equal width at the
    // maximum; bounds.right is exclusive, so a plain click there misses
    // the hit test and the slider never reaches its maximum (BUG-007).
    // DragElementTo presses inside the track and moves to the exact
    // offset, where the window's own clamping maps width to the maximum.
    const int xOffset = std::clamp(static_cast<int>(std::lround(fraction * width)), 0, width);
    const int y = element->bounds.top + (element->bounds.bottom - element->bounds.top) / 2;
    const double oldValue = element->rangeValue;
    const HRESULT result = DragElementTo(element->bounds.left + xOffset, y);
    if (SUCCEEDED(result) && clamped != oldValue) {
      RaisePropertyChanged(UIA_RangeValueValuePropertyId, oldValue, clamped);
    }
    return result;
  }

  IFACEMETHODIMP get_Value(double *value) override {
    return RangeProperty(value, &AccessibilityElement::rangeValue);
  }

  IFACEMETHODIMP get_IsReadOnly(BOOL *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    if (CanValue()) {
      const LONG style = GetWindowLongW(Element()->hwnd, GWL_STYLE);
      *value = (style & ES_READONLY) != 0 ? TRUE : FALSE;
      return S_OK;
    }
    if (!CanRangeValue()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    *value = FALSE;
    return S_OK;
  }

  IFACEMETHODIMP get_Minimum(double *value) override {
    return RangeProperty(value, &AccessibilityElement::rangeMinimum);
  }

  IFACEMETHODIMP get_Maximum(double *value) override {
    return RangeProperty(value, &AccessibilityElement::rangeMaximum);
  }

  IFACEMETHODIMP get_LargeChange(double *value) override {
    return RangeProperty(value, &AccessibilityElement::rangeLargeChange);
  }

  IFACEMETHODIMP get_SmallChange(double *value) override {
    return RangeProperty(value, &AccessibilityElement::rangeSmallChange);
  }

  // IValueProvider for native Edit children whose host provider omits
  // ValuePattern. Value is read live from the HWND; SetValue writes back
  // unless the control is read-only.
  IFACEMETHODIMP SetValue(LPCWSTR value) override {
    if (!CanValue()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    HWND edit = Element()->hwnd;
    if ((GetWindowLongW(edit, GWL_STYLE) & ES_READONLY) != 0) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    return SetWindowTextW(edit, value != nullptr ? value : L"") ? S_OK : E_FAIL;
  }

  IFACEMETHODIMP get_Value(BSTR *value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (!CanValue()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    HWND edit = Element()->hwnd;
    const int length = GetWindowTextLengthW(edit);
    std::wstring text(static_cast<size_t>(std::max(length, 0)) + 1, L'\0');
    const int copied = GetWindowTextW(edit, text.data(), static_cast<int>(text.size()));
    text.resize(static_cast<size_t>(std::max(copied, 0)));
    *value = SysAllocStringLen(text.data(), static_cast<UINT>(text.size()));
    return *value != nullptr || text.empty() ? S_OK : E_OUTOFMEMORY;
  }

  // ITextProvider for native Edit children (see EditTextRangeProvider).
  IFACEMETHODIMP GetSelection(SAFEARRAY **ranges) override {
    if (ranges == nullptr) {
      return E_POINTER;
    }
    *ranges = nullptr;
    if (!CanValue()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    DWORD selectionStart = 0;
    DWORD selectionEnd = 0;
    SendMessageW(Element()->hwnd, EM_GETSEL, reinterpret_cast<WPARAM>(&selectionStart),
                 reinterpret_cast<LPARAM>(&selectionEnd));
    return MakeRangeArray(ranges, static_cast<int>(selectionStart), static_cast<int>(selectionEnd));
  }

  IFACEMETHODIMP GetVisibleRanges(SAFEARRAY **ranges) override {
    return get_DocumentRangeArray(ranges);
  }

  IFACEMETHODIMP RangeFromChild(IRawElementProviderSimple *, ITextRangeProvider **range) override {
    if (range == nullptr) {
      return E_POINTER;
    }
    *range = nullptr;
    return E_INVALIDARG;
  }

  IFACEMETHODIMP RangeFromPoint(UiaPoint, ITextRangeProvider **range) override {
    return get_DocumentRange(range);
  }

  IFACEMETHODIMP get_DocumentRange(ITextRangeProvider **range) override {
    if (range == nullptr) {
      return E_POINTER;
    }
    *range = nullptr;
    if (!CanValue()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    HWND edit = Element()->hwnd;
    const int length = std::max(GetWindowTextLengthW(edit), 0);
    *range = new (std::nothrow)
        EditTextRangeProvider(edit, static_cast<IRawElementProviderSimple *>(this), 0, length);
    return *range != nullptr ? S_OK : E_OUTOFMEMORY;
  }

  IFACEMETHODIMP get_SupportedTextSelection(SupportedTextSelection *selection) override {
    if (selection == nullptr) {
      return E_POINTER;
    }
    *selection = SupportedTextSelection_Single;
    return S_OK;
  }

private:
  HRESULT MakeRangeArray(SAFEARRAY **ranges, int start, int end) {
    SAFEARRAYBOUND bound{1, 0};
    *ranges = SafeArrayCreate(VT_UNKNOWN, 1, &bound);
    if (*ranges == nullptr) {
      return E_OUTOFMEMORY;
    }
    ITextRangeProvider *range = new (std::nothrow) EditTextRangeProvider(
        Element()->hwnd, static_cast<IRawElementProviderSimple *>(this), start, end);
    if (range == nullptr) {
      SafeArrayDestroy(*ranges);
      *ranges = nullptr;
      return E_OUTOFMEMORY;
    }
    LONG index = 0;
    IUnknown *unknown = static_cast<IUnknown *>(range);
    const HRESULT result = SafeArrayPutElement(*ranges, &index, unknown);
    range->Release();
    return result;
  }

  HRESULT get_DocumentRangeArray(SAFEARRAY **ranges) {
    if (ranges == nullptr) {
      return E_POINTER;
    }
    *ranges = nullptr;
    if (!CanValue()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    const int length = std::max(GetWindowTextLengthW(Element()->hwnd), 0);
    return MakeRangeArray(ranges, 0, length);
  }

  ~WindowAutomationProvider() = default;

  bool IsRoot() const noexcept {
    return elementIndex_ < 0;
  }

  bool CanInvoke() const noexcept {
    const AccessibilityElement *element = Element();
    return element != nullptr && element->invoke && element->hwnd == nullptr;
  }

  bool IsVirtualElement() const noexcept {
    const AccessibilityElement *element = Element();
    return element != nullptr && element->hwnd == nullptr && IsWindow(hwnd_);
  }

  bool CanToggle() const noexcept {
    const AccessibilityElement *element = Element();
    return IsVirtualElement() &&
           (element->toggleable || element->controlType == UIA_CheckBoxControlTypeId);
  }

  bool CanSelect() const noexcept {
    const AccessibilityElement *element = Element();
    return IsVirtualElement() &&
           (element->selectable || element->controlType == UIA_TabItemControlTypeId ||
            element->controlType == UIA_RadioButtonControlTypeId ||
            element->controlType == UIA_ListItemControlTypeId);
  }

  bool CanExpandCollapse() const noexcept {
    const AccessibilityElement *element = Element();
    return IsVirtualElement() &&
           (element->expandable || element->controlType == UIA_ComboBoxControlTypeId);
  }

  bool CanRangeValue() const noexcept {
    const AccessibilityElement *element = Element();
    return IsVirtualElement() && element->controlType == UIA_SliderControlTypeId &&
           element->rangeMaximum > element->rangeMinimum;
  }

  bool CanValue() const noexcept {
    const AccessibilityElement *element = Element();
    return element != nullptr && element->hwnd != nullptr &&
           element->controlType == UIA_EditControlTypeId;
  }

  // A disabled element (or a disabled host window) must reject pattern
  // actions instead of receiving a synthetic click the mouse could never
  // deliver (BUG-030).
  bool IsActionEnabled() const noexcept {
    const AccessibilityElement *element = Element();
    return element != nullptr && element->enabled && IsWindowEnabled(hwnd_);
  }

  // Actions are delivered as posted mouse messages, so the new state is
  // not readable yet when the pattern call returns. Notify clients with
  // the value the action establishes; the live getters remain the source
  // of truth if a click ever fails to change state (BUG-006).
  void RaisePropertyChanged(PROPERTYID propertyId, long oldValue, long newValue) noexcept {
    VARIANT oldVariant{};
    VARIANT newVariant{};
    oldVariant.vt = VT_I4;
    oldVariant.lVal = oldValue;
    newVariant.vt = VT_I4;
    newVariant.lVal = newValue;
    (void)UiaRaiseAutomationPropertyChangedEvent(static_cast<IRawElementProviderSimple *>(this),
                                                 propertyId, oldVariant, newVariant);
  }

  void RaisePropertyChanged(PROPERTYID propertyId, bool oldValue, bool newValue) noexcept {
    VARIANT oldVariant{};
    VARIANT newVariant{};
    oldVariant.vt = VT_BOOL;
    oldVariant.boolVal = oldValue ? VARIANT_TRUE : VARIANT_FALSE;
    newVariant.vt = VT_BOOL;
    newVariant.boolVal = newValue ? VARIANT_TRUE : VARIANT_FALSE;
    (void)UiaRaiseAutomationPropertyChangedEvent(static_cast<IRawElementProviderSimple *>(this),
                                                 propertyId, oldVariant, newVariant);
  }

  void RaisePropertyChanged(PROPERTYID propertyId, double oldValue, double newValue) noexcept {
    VARIANT oldVariant{};
    VARIANT newVariant{};
    oldVariant.vt = VT_R8;
    oldVariant.dblVal = oldValue;
    newVariant.vt = VT_R8;
    newVariant.dblVal = newValue;
    (void)UiaRaiseAutomationPropertyChangedEvent(static_cast<IRawElementProviderSimple *>(this),
                                                 propertyId, oldVariant, newVariant);
  }

  HRESULT ClickElementAt(int x, int y) noexcept {
    if (!IsWindow(hwnd_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    const LPARAM position = MAKELPARAM(x, y);
    if (!PostMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, position) ||
        !PostMessageW(hwnd_, WM_LBUTTONUP, 0, position)) {
      return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
  }

  // Press inside the element, drag to (x, y), release there. Slider drag
  // handling clamps the move position to the track, so x == bounds.right
  // (exclusive, unreachable by a plain click) still sets the maximum.
  HRESULT DragElementTo(int x, int y) noexcept {
    if (!IsWindow(hwnd_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    if (!IsActionEnabled()) {
      return UIA_E_ELEMENTNOTENABLED;
    }
    const AccessibilityElement *element = Element();
    const int pressX = std::clamp(x, static_cast<int>(element->bounds.left),
                                  std::max(static_cast<int>(element->bounds.left),
                                           static_cast<int>(element->bounds.right) - 1));
    const int pressY = std::clamp(y, static_cast<int>(element->bounds.top),
                                  std::max(static_cast<int>(element->bounds.top),
                                           static_cast<int>(element->bounds.bottom) - 1));
    if (!PostMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(pressX, pressY)) ||
        !PostMessageW(hwnd_, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(x, y)) ||
        !PostMessageW(hwnd_, WM_LBUTTONUP, 0, MAKELPARAM(x, y))) {
      return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
  }

  HRESULT ClickElementCenter() noexcept {
    const AccessibilityElement *element = Element();
    if (element == nullptr) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    const int x = element->bounds.left + (element->bounds.right - element->bounds.left) / 2;
    const int y = element->bounds.top + (element->bounds.bottom - element->bounds.top) / 2;
    return ClickElementAt(x, y);
  }

  HRESULT RangeProperty(double *value, double AccessibilityElement::*member) noexcept {
    if (value == nullptr) {
      return E_POINTER;
    }
    if (!CanRangeValue()) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }
    *value = Element()->*member;
    return S_OK;
  }

  bool IsHwndOverrideElement() const noexcept {
    const AccessibilityElement *element = Element();
    return element != nullptr && element->hwnd != nullptr;
  }

  int FirstElementIndex() const noexcept {
    return Elements()->empty() ? -1 : 0;
  }

  int LastElementIndex() const noexcept {
    const auto *elements = Elements();
    return elements->empty() ? -1 : static_cast<int>(elements->size() - 1);
  }

  // Position of this element in the current live list; indices shift as
  // controls appear or disappear, so navigation must not trust the index
  // captured when the provider was created.
  int CurrentElementIndex() const noexcept {
    const auto *elements = Elements();
    if (elementId_ != 0) {
      for (size_t i = 0; i < elements->size(); ++i) {
        if ((*elements)[i].id == elementId_) {
          return static_cast<int>(i);
        }
      }
      return -1;
    }
    return elementIndex_ < static_cast<int>(elements->size()) ? elementIndex_ : -1;
  }

  int PreviousElementIndex() const noexcept {
    const int current = CurrentElementIndex();
    return current > 0 ? current - 1 : -1;
  }

  int NextElementIndex() const noexcept {
    const int current = CurrentElementIndex();
    if (current < 0 || current + 1 >= static_cast<int>(Elements()->size())) {
      return -1;
    }
    return current + 1;
  }

  // Rebuilds the element list from the live source (BUG-006). UIA normally
  // calls server-side providers on the window's own thread; if a call ever
  // arrives on another thread we keep serving the last cache instead of
  // touching window state unsafely. The previous cache generation is kept
  // alive so pointers handed out by an outer call stay valid across a
  // nested refresh.
  const std::vector<AccessibilityElement> *Elements() const noexcept {
    if (source_ && *source_ && IsWindow(hwnd_) &&
        GetWindowThreadProcessId(hwnd_, nullptr) == GetCurrentThreadId()) {
      try {
        auto fresh = std::make_shared<const std::vector<AccessibilityElement>>((*source_)());
        previousCache_ = cache_;
        cache_ = std::move(fresh);
      } catch (...) {
        // Keep serving the last good cache.
      }
    }
    if (!cache_) {
      static const std::vector<AccessibilityElement> empty;
      return &empty;
    }
    return cache_.get();
  }

  const AccessibilityElement *Element() const noexcept {
    if (IsRoot()) {
      return nullptr;
    }
    const auto *elements = Elements();
    // Identity is the element id when one exists: indices shift when a
    // window adds or removes controls, ids do not.
    if (elementId_ != 0) {
      const auto found = std::find_if(
          elements->begin(), elements->end(),
          [this](const AccessibilityElement &candidate) { return candidate.id == elementId_; });
      if (found != elements->end()) {
        return &*found;
      }
      return nullptr;
    }
    if (elementIndex_ >= static_cast<int>(elements->size())) {
      return nullptr;
    }
    return &(*elements)[static_cast<size_t>(elementIndex_)];
  }

  HRESULT CreateRoot(IRawElementProviderFragment **value) noexcept {
    auto *provider =
        new (std::nothrow) WindowAutomationProvider(hwnd_, windowName_, source_, cache_, -1);
    if (provider == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderFragment *>(provider);
    return S_OK;
  }

  HRESULT CreateRoot(IRawElementProviderFragmentRoot **value) noexcept {
    auto *provider =
        new (std::nothrow) WindowAutomationProvider(hwnd_, windowName_, source_, cache_, -1);
    if (provider == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderFragmentRoot *>(provider);
    return S_OK;
  }

  HRESULT CreateElement(int index, IRawElementProviderFragment **value) noexcept {
    const auto *elements = Elements();
    if (index < 0 || index >= static_cast<int>(elements->size())) {
      return E_INVALIDARG;
    }
    auto *provider = new (std::nothrow) WindowAutomationProvider(
        hwnd_, windowName_, source_, cache_, index, (*elements)[static_cast<size_t>(index)].id);
    if (provider == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderFragment *>(provider);
    return S_OK;
  }

  LONG references_ = 1;
  HWND hwnd_ = nullptr;
  std::wstring windowName_;
  std::shared_ptr<const AccessibilityElementSource> source_;
  mutable std::shared_ptr<const std::vector<AccessibilityElement>> cache_;
  mutable std::shared_ptr<const std::vector<AccessibilityElement>> previousCache_;
  int elementIndex_ = -1;
  int elementId_ = 0;
};

} // namespace

bool HandleAccessibilityGetObject(HWND hwnd, WPARAM wParam, LPARAM lParam,
                                  const std::wstring &windowName,
                                  const std::vector<AccessibilityElement> &elements,
                                  LRESULT &result) noexcept {
  // Snapshot fallback for callers that cannot supply a live source.
  return HandleAccessibilityGetObject(hwnd, wParam, lParam, windowName,
                                      AccessibilityElementSource{[elements] { return elements; }},
                                      result);
}

bool HandleAccessibilityGetObject(HWND hwnd, WPARAM wParam, LPARAM lParam,
                                  const std::wstring &windowName, AccessibilityElementSource source,
                                  LRESULT &result) noexcept {
  if (static_cast<DWORD>(lParam) != static_cast<DWORD>(UiaRootObjectId)) {
    return false;
  }
  if (!IsWindow(hwnd)) {
    result = 0;
    return true;
  }

  try {
    auto sharedSource = std::make_shared<const AccessibilityElementSource>(std::move(source));
    auto initialElements =
        std::make_shared<const std::vector<AccessibilityElement>>((*sharedSource)());
    auto *provider = new (std::nothrow) WindowAutomationProvider(
        hwnd, windowName, std::move(sharedSource), std::move(initialElements), -1);
    if (provider == nullptr) {
      result = 0;
      return true;
    }
    result = UiaReturnRawElementProvider(hwnd, wParam, lParam,
                                         static_cast<IRawElementProviderSimple *>(provider));
    provider->Release();
    return true;
  } catch (...) {
    result = 0;
    return true;
  }
}

} // namespace suborno::app
