#pragma once

#include "ComServer.h"

#ifdef _WIN32
#include <unknwn.h>

namespace suborno::com {
template <typename T> class ClassFactoryBase : public IClassFactory {
public:
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override;
  ULONG STDMETHODCALLTYPE AddRef() override;
  ULONG STDMETHODCALLTYPE Release() override;
  HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown *outer, REFIID iid, void **object) override;
  HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override;

private:
  long refs_ = 1;
};
} // namespace suborno::com
#endif