#include <msctf.h>

namespace suborno::tsf::events {
bool IsValidEditRecord(ITfEditRecord *record) noexcept {
  return record != nullptr;
}
} // namespace suborno::tsf::events