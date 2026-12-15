#include <msctf.h>

namespace suborno::tsf::events {
bool ValidateThreadManager(ITfThreadMgr *manager) noexcept {
  return manager != nullptr;
}
} // namespace suborno::tsf::events