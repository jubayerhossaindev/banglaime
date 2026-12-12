// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Suborno IME Authors
// CI diagnostic using the same profile activation API as the Top Bar.
#include "../src/tsf/Globals.h"
#include "../src/tsf/ProfileActivation.h"
#include <array>
#include <iostream>
namespace {
struct Entry { const GUID* guid; suborno::engine::LayoutId layout; const wchar_t* name; };
constexpr std::array<Entry, 5> profiles = {{
 {&suborno::tsf::GuidProfileSuborno,suborno::engine::LayoutId::BornoPhonetic,L"Borno Phonetic"},
 {&suborno::tsf::GuidProfileAvroPhonetic,suborno::engine::LayoutId::AvroPhonetic,L"Avro Phonetic"},
 {&suborno::tsf::GuidProfileKhipro,suborno::engine::LayoutId::Khipro,L"Khipro"},
 {&suborno::tsf::GuidProfileNational,suborno::engine::LayoutId::National,L"National (Jatiyo)"},
 {&suborno::tsf::GuidProfileProbhat,suborno::engine::LayoutId::Probhat,L"Probhat"},
}};
}
int wmain(int argc,wchar_t** argv) {
  if(argc!=2){std::wcerr<<L"Usage: SubornoTsfProfileActivate.exe {PROFILE-GUID}\n";return 2;}
  GUID guid{}; HRESULT hr=CLSIDFromString(argv[1],&guid);
  if(FAILED(hr)){std::wcerr<<L"FAIL: invalid profile GUID.\n";return 2;}
  const Entry* selected=nullptr;
  for(const auto& entry:profiles)if(IsEqualGUID(*entry.guid,guid)){selected=&entry;break;}
  if(!selected){std::wcerr<<L"FAIL: unknown Suborno profile.\n";return 2;}
  hr=suborno::tsf::ActivateLayoutProfile(selected->layout);
  if(hr!=S_OK){std::wcerr<<L"FAIL: activation HRESULT=0x"<<std::hex<<static_cast<unsigned long>(hr)<<L"\n";return 1;}
  std::wcout<<L"PASS: "<<selected->name<<L" activated session-wide; LANGID=0x0409\n";return 0;
}
