// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors

#include "AccessibilityProvider.h"

#include <algorithm>
#include <memory>
#include <new>
#include <utility>

namespace suborno::app {

namespace {

class WindowAutomationProvider final : public IRawElementProviderSimple,
                                       public IRawElementProviderFragment,
                                       public IRawElementProviderFragmentRoot,
                                       public IInvokeProvider {
public:
  WindowAutomationProvider(HWND hwnd, std::wstring windowName,
                           std::shared_ptr<const std::vector<AccessibilityElement>> elements,
                           std::vector<HWND> embeddedHwnds, int elementIndex) noexcept
      : hwnd_(hwnd), windowName_(std::move(windowName)), elements_(std::move(elements)),
        embeddedHwnds_(std::move(embeddedHwnds)), elementIndex_(elementIndex) {}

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
    return S_OK;
  }

  IFACEMETHODIMP GetPatternProvider(PATTERNID patternId, IUnknown **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (patternId == UIA_InvokePatternId && CanInvoke()) {
      *value = static_cast<IInvokeProvider *>(this);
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
      std::wstring id = L"Suborno.Window";
      if (!IsRoot()) {
        id = L"Suborno.Control." + std::to_wstring(element ? element->id : elementIndex_);
      }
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
      value->boolVal = IsRoot() ? VARIANT_TRUE : VARIANT_TRUE;
    } else if (propertyId == UIA_IsEnabledPropertyId) {
      value->vt = VT_BOOL;
      value->boolVal = IsWindowEnabled(hwnd_) && (element == nullptr || element->enabled)
                           ? VARIANT_TRUE
                           : VARIANT_FALSE;
    } else if (propertyId == UIA_IsOffscreenPropertyId) {
      value->vt = VT_BOOL;
      value->boolVal = IsWindowVisible(hwnd_) ? VARIANT_FALSE : VARIANT_TRUE;
    } else if (propertyId == UIA_IsKeyboardFocusablePropertyId) {
      value->vt = VT_BOOL;
      // These elements are invoked through the same hit-test path as pointer
      // activation. They are not advertised as tab stops until a real focus
      // model is available for each owner-drawn surface.
      value->boolVal = VARIANT_FALSE;
    } else if (propertyId == UIA_HasKeyboardFocusPropertyId) {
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
    if (!IsRoot()) {
      return S_OK;
    }
    return UiaHostProviderFromHwnd(hwnd_, value);
  }

  IFACEMETHODIMP Navigate(NavigateDirection direction,
                          IRawElementProviderFragment **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (!IsWindow(hwnd_) || !elements_) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }

    if (IsRoot()) {
      if ((direction == NavigateDirection_FirstChild || direction == NavigateDirection_LastChild) &&
          !elements_->empty()) {
        const int index =
            direction == NavigateDirection_FirstChild ? 0 : static_cast<int>(elements_->size() - 1);
        return CreateElement(index, value);
      }
      return S_OK;
    }

    if (direction == NavigateDirection_Parent) {
      return CreateRoot(value);
    }
    if (direction == NavigateDirection_PreviousSibling && elementIndex_ > 0) {
      return CreateElement(elementIndex_ - 1, value);
    }
    if (direction == NavigateDirection_NextSibling &&
        elementIndex_ + 1 < static_cast<int>(elements_->size())) {
      return CreateElement(elementIndex_ + 1, value);
    }
    return S_OK;
  }

  IFACEMETHODIMP GetRuntimeId(SAFEARRAY **value) override {
    if (value == nullptr) {
      return E_POINTER;
    }
    *value = nullptr;
    if (IsRoot()) {
      // A top-level fragment hosted in an HWND uses the host provider's ID.
      return S_OK;
    }

    LONG runtimeId[] = {UiaAppendRuntimeId, elementIndex_ + 1};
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
      bounds = element->bounds;
      MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT *>(&bounds), 2);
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
    *value = nullptr;
    if (!IsRoot() || embeddedHwnds_.empty()) {
      return S_OK;
    }

    std::vector<IRawElementProviderSimple *> providers;
    try {
      providers.reserve(embeddedHwnds_.size());
    } catch (...) {
      return E_OUTOFMEMORY;
    }

    for (HWND child : embeddedHwnds_) {
      if (!IsWindow(child)) {
        continue;
      }
      IRawElementProviderSimple *provider = nullptr;
      const HRESULT hostResult = UiaHostProviderFromHwnd(child, &provider);
      if (FAILED(hostResult) || provider == nullptr) {
        for (auto *created : providers) {
          created->Release();
        }
        return FAILED(hostResult) ? hostResult : E_UNEXPECTED;
      }
      providers.push_back(provider);
    }

    if (providers.empty()) {
      return S_OK;
    }

    SAFEARRAY *roots = SafeArrayCreateVector(VT_UNKNOWN, 0,
                                             static_cast<ULONG>(providers.size()));
    if (roots == nullptr) {
      for (auto *provider : providers) {
        provider->Release();
      }
      return E_OUTOFMEMORY;
    }

    for (size_t i = 0; i < providers.size(); ++i) {
      LONG index = static_cast<LONG>(i);
      const HRESULT putResult = SafeArrayPutElement(
          roots, &index, static_cast<IUnknown *>(providers[i]));
      providers[i]->Release();
      providers[i] = nullptr;
      if (FAILED(putResult)) {
        for (size_t remaining = i + 1; remaining < providers.size(); ++remaining) {
          providers[remaining]->Release();
        }
        SafeArrayDestroy(roots);
        return putResult;
      }
    }

    *value = roots;
    return S_OK;
  }

  IFACEMETHODIMP SetFocus() override {
    // Owner-drawn virtual children are not true keyboard-focus targets yet.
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
    if (!IsRoot() || !IsWindow(hwnd_) || !elements_) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }

    POINT point{static_cast<LONG>(x), static_cast<LONG>(y)};
    if (!ScreenToClient(hwnd_, &point)) {
      return HRESULT_FROM_WIN32(GetLastError());
    }
    for (size_t i = 0; i < elements_->size(); ++i) {
      if (PtInRect(&(*elements_)[i].bounds, point)) {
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
    return S_OK;
  }

  IFACEMETHODIMP Invoke() override {
    const AccessibilityElement *element = Element();
    if (element == nullptr || !element->invoke || !IsWindow(hwnd_)) {
      return UIA_E_ELEMENTNOTAVAILABLE;
    }

    const int x = element->bounds.left + (element->bounds.right - element->bounds.left) / 2;
    const int y = element->bounds.top + (element->bounds.bottom - element->bounds.top) / 2;
    const LPARAM position = MAKELPARAM(x, y);
    if (!PostMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, position) ||
        !PostMessageW(hwnd_, WM_LBUTTONUP, 0, position)) {
      return HRESULT_FROM_WIN32(GetLastError());
    }
    return S_OK;
  }

private:
  ~WindowAutomationProvider() = default;

  bool IsRoot() const noexcept {
    return elementIndex_ < 0;
  }

  bool CanInvoke() const noexcept {
    const AccessibilityElement *element = Element();
    return element != nullptr && element->invoke;
  }

  const AccessibilityElement *Element() const noexcept {
    if (IsRoot() || !elements_ || elementIndex_ >= static_cast<int>(elements_->size())) {
      return nullptr;
    }
    return &(*elements_)[static_cast<size_t>(elementIndex_)];
  }

  HRESULT CreateRoot(IRawElementProviderFragment **value) noexcept {
    auto *provider = new (std::nothrow)
        WindowAutomationProvider(hwnd_, windowName_, elements_, embeddedHwnds_, -1);
    if (provider == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderFragment *>(provider);
    return S_OK;
  }

  HRESULT CreateRoot(IRawElementProviderFragmentRoot **value) noexcept {
    auto *provider = new (std::nothrow)
        WindowAutomationProvider(hwnd_, windowName_, elements_, embeddedHwnds_, -1);
    if (provider == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderFragmentRoot *>(provider);
    return S_OK;
  }

  HRESULT CreateElement(int index, IRawElementProviderFragment **value) noexcept {
    if (!elements_ || index < 0 || index >= static_cast<int>(elements_->size())) {
      return E_INVALIDARG;
    }
    auto *provider =
        new (std::nothrow)
        WindowAutomationProvider(hwnd_, windowName_, elements_, embeddedHwnds_, index);
    if (provider == nullptr) {
      return E_OUTOFMEMORY;
    }
    *value = static_cast<IRawElementProviderFragment *>(provider);
    return S_OK;
  }

  LONG references_ = 1;
  HWND hwnd_ = nullptr;
  std::wstring windowName_;
  std::shared_ptr<const std::vector<AccessibilityElement>> elements_;
  std::vector<HWND> embeddedHwnds_;
  int elementIndex_ = -1;
};

} // namespace

bool HandleAccessibilityGetObject(HWND hwnd, WPARAM wParam, LPARAM lParam,
                                  const std::wstring &windowName,
                                  const std::vector<AccessibilityElement> &elements,
                                  LRESULT &result,
                                  const std::vector<HWND> &embeddedHwnds) noexcept {
  if (static_cast<DWORD>(lParam) != static_cast<DWORD>(UiaRootObjectId)) {
    return false;
  }
  if (!IsWindow(hwnd)) {
    result = 0;
    return true;
  }

  try {
    auto sharedElements = std::make_shared<const std::vector<AccessibilityElement>>(elements);
    auto *provider = new (std::nothrow)
        WindowAutomationProvider(hwnd, windowName, std::move(sharedElements), embeddedHwnds, -1);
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
