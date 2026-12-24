// Copyright (C) 2026 Jubayer Hossain
// SPDX-License-Identifier: GPL-3.0-or-later

#include "DisplayAttribute.h"

#include <new>

#include "../Globals.h"
#include "com/ComBoundary.h"

namespace suborno::tsf {
namespace {

constexpr ULONG kAttributeCount = 2;

struct AttributeEntry {
  const GUID *guid;
  const wchar_t *description;
  const TF_DISPLAYATTRIBUTE *attr;
};

} // namespace

const TF_DISPLAYATTRIBUTE kInputDisplayAttr = {.crText = {.type = TF_CT_NONE, .cr = 0},
                                               .crBk = {.type = TF_CT_NONE, .cr = 0},
                                               .lsStyle = TF_LS_DOT,
                                               .fBoldLine = FALSE,
                                               .crLine = {.type = TF_CT_NONE, .cr = 0},
                                               .bAttr = TF_ATTR_INPUT};

const TF_DISPLAYATTRIBUTE kConvertedDisplayAttr = {.crText = {.type = TF_CT_NONE, .cr = 0},
                                                   .crBk = {.type = TF_CT_NONE, .cr = 0},
                                                   .lsStyle = TF_LS_SOLID,
                                                   .fBoldLine = FALSE,
                                                   .crLine = {.type = TF_CT_NONE, .cr = 0},
                                                   .bAttr = TF_ATTR_TARGET_CONVERTED};

DisplayAttributeInfo::DisplayAttributeInfo(REFGUID guid, const wchar_t *desc,
                                           const TF_DISPLAYATTRIBUTE &attr)
    : guid_(guid), description_(desc), defaultAttr_(attr), currentAttr_(attr) {
  DllAddRef();
}

DisplayAttributeInfo::~DisplayAttributeInfo() = default;

HRESULT STDMETHODCALLTYPE DisplayAttributeInfo::QueryInterface(REFIID riid, void **ppvObj) {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  if (riid == IID_IUnknown || riid == IID_ITfDisplayAttributeInfo) {
    *ppvObj = static_cast<ITfDisplayAttributeInfo *>(this);
    AddRef();
    return S_OK;
  }
  *ppvObj = nullptr;
  return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE DisplayAttributeInfo::AddRef() {
  return refCount_.fetch_add(1) + 1;
}

ULONG STDMETHODCALLTYPE DisplayAttributeInfo::Release() {
  const ULONG remaining = refCount_.fetch_sub(1) - 1;
  if (remaining == 0) {
    DllRelease();
    delete this;
  }
  return remaining;
}

HRESULT STDMETHODCALLTYPE DisplayAttributeInfo::GetGUID(GUID *pguid) {
  if (pguid == nullptr) {
    return E_INVALIDARG;
  }
  *pguid = guid_;
  return S_OK;
}

HRESULT STDMETHODCALLTYPE DisplayAttributeInfo::GetDescription(BSTR *pbstrDesc) {
  if (pbstrDesc == nullptr) {
    return E_INVALIDARG;
  }
  *pbstrDesc = SysAllocString(description_);
  return *pbstrDesc != nullptr ? S_OK : E_OUTOFMEMORY;
}

HRESULT STDMETHODCALLTYPE DisplayAttributeInfo::GetAttributeInfo(TF_DISPLAYATTRIBUTE *pda) {
  if (pda == nullptr) {
    return E_INVALIDARG;
  }
  *pda = currentAttr_;
  return S_OK;
}

HRESULT STDMETHODCALLTYPE DisplayAttributeInfo::SetAttributeInfo(const TF_DISPLAYATTRIBUTE *pda) {
  if (pda == nullptr) {
    return E_INVALIDARG;
  }
  currentAttr_ = *pda;
  return S_OK;
}

HRESULT STDMETHODCALLTYPE DisplayAttributeInfo::Reset() {
  currentAttr_ = defaultAttr_;
  return S_OK;
}

EnumDisplayAttributeInfo::EnumDisplayAttributeInfo() {
  DllAddRef();
}

EnumDisplayAttributeInfo::~EnumDisplayAttributeInfo() = default;

HRESULT STDMETHODCALLTYPE EnumDisplayAttributeInfo::QueryInterface(REFIID riid, void **ppvObj) {
  if (ppvObj == nullptr) {
    return E_INVALIDARG;
  }
  if (riid == IID_IUnknown || riid == IID_IEnumTfDisplayAttributeInfo) {
    *ppvObj = static_cast<IEnumTfDisplayAttributeInfo *>(this);
    AddRef();
    return S_OK;
  }
  *ppvObj = nullptr;
  return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE EnumDisplayAttributeInfo::AddRef() {
  return refCount_.fetch_add(1) + 1;
}

ULONG STDMETHODCALLTYPE EnumDisplayAttributeInfo::Release() {
  const ULONG remaining = refCount_.fetch_sub(1) - 1;
  if (remaining == 0) {
    DllRelease();
    delete this;
  }
  return remaining;
}

HRESULT STDMETHODCALLTYPE EnumDisplayAttributeInfo::Clone(IEnumTfDisplayAttributeInfo **ppEnum) {
  if (ppEnum == nullptr) {
    return E_INVALIDARG;
  }
  auto *clone = new (std::nothrow) EnumDisplayAttributeInfo();
  if (clone == nullptr) {
    return E_OUTOFMEMORY;
  }
  clone->position_ = position_;
  *ppEnum = clone;
  return S_OK;
}

HRESULT STDMETHODCALLTYPE EnumDisplayAttributeInfo::Next(ULONG ulCount,
                                                         ITfDisplayAttributeInfo **rgInfo,
                                                         ULONG *pcFetched) {
  if (pcFetched != nullptr) {
    *pcFetched = 0;
  }
  if (ulCount == 0) {
    return S_OK;
  }
  if (rgInfo == nullptr) {
    return E_INVALIDARG;
  }

  const AttributeEntry entries[kAttributeCount] = {{.guid = &GuidDisplayAttributeInput,
                                                    .description = L"Suborno Composing Input",
                                                    .attr = &kInputDisplayAttr},
                                                   {.guid = &GuidDisplayAttributeConverted,
                                                    .description = L"Suborno Converted Text",
                                                    .attr = &kConvertedDisplayAttr}};

  ULONG fetched = 0;
  while (fetched < ulCount && position_ < kAttributeCount) {
    const AttributeEntry &entry = entries[position_];
    auto *info =
        new (std::nothrow) DisplayAttributeInfo(*entry.guid, entry.description, *entry.attr);
    if (info == nullptr) {
      // pcFetched deliberately stays at zero here, matching the established
      // behaviour even if an earlier element was already handed out.
      return E_OUTOFMEMORY;
    }
    rgInfo[fetched] = info;
    ++fetched;
    ++position_;
  }

  if (pcFetched != nullptr) {
    *pcFetched = fetched;
  }
  return fetched == ulCount ? S_OK : S_FALSE;
}

HRESULT STDMETHODCALLTYPE EnumDisplayAttributeInfo::Reset() {
  position_ = 0;
  return S_OK;
}

HRESULT STDMETHODCALLTYPE EnumDisplayAttributeInfo::Skip(ULONG ulCount) {
  // Saturating advance: a count near ULONG_MAX must clamp at the end, not
  // wrap position_ back inside the sequence. S_OK only when the full
  // requested count was skipped; landing exactly on the end still counts.
  const com::EnumSkipResult result =
      com::AdvanceEnumeratorPosition(position_, ulCount, kAttributeCount);
  position_ = result.position;
  return result.skippedAll ? S_OK : S_FALSE;
}

} // namespace suborno::tsf
