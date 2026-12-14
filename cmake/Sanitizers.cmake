include_guard(GLOBAL)

option(SUBORNO_ENABLE_SANITIZERS "Enable address and undefined sanitizers" OFF)

function(suborno_enable_sanitizers target_name)
  if(SUBORNO_ENABLE_SANITIZERS AND NOT MSVC)
    target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
  endif()
endfunction()
