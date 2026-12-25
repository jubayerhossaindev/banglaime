# SPDX-FileCopyrightText: 2026 Suborno IME Authors
# SPDX-License-Identifier: GPL-3.0-or-later

# dictc compiles the auto-correct TSV source into the sorted .sbd
# image the runtime memory-maps. It runs at build time on every
# platform (the image format is little-endian and identical
# everywhere), so the shipped dictionary is always generated from
# the auditable TSV in the repository, never committed as a blob.
add_executable(suborno_dictc dictc/main.cpp)
target_link_libraries(suborno_dictc PRIVATE suborno_engine)
suborno_configure_cpp_target(suborno_dictc)
suborno_enable_sanitizers(suborno_dictc)

add_custom_command(
  OUTPUT "${SUBORNO_AUTOCORRECT_SBD}"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_BINARY_DIR}/generated"
  COMMAND "$<TARGET_FILE:suborno_dictc>"
          "${CMAKE_SOURCE_DIR}/resources/dictionaries/autocorrect.tsv" "${SUBORNO_AUTOCORRECT_SBD}"
  DEPENDS suborno_dictc "${CMAKE_SOURCE_DIR}/resources/dictionaries/autocorrect.tsv"
  COMMENT "dictc: autocorrect.tsv -> autocorrect.sbd"
  VERBATIM)
add_custom_target(suborno_autocorrect_sbd ALL DEPENDS "${SUBORNO_AUTOCORRECT_SBD}")

# Own payload packer for the single-file custom native setup. It appends
# the checksummed archive implemented in apps/installer/PayloadArchive.cpp;
# no third-party installer/archive dependency is involved.
add_executable(suborno_payload_pack payload-pack/main.cpp
                                    "${CMAKE_SOURCE_DIR}/apps/installer/PayloadArchive.cpp")
target_include_directories(suborno_payload_pack
                           PRIVATE "${CMAKE_SOURCE_DIR}/apps/installer")
suborno_configure_cpp_target(suborno_payload_pack)
suborno_enable_sanitizers(suborno_payload_pack)
