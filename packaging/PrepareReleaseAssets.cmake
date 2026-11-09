include("${CMAKE_CURRENT_LIST_DIR}/ReleaseCommon.cmake")
if(NOT DEFINED ARTIFACTS OR NOT IS_DIRECTORY "${ARTIFACTS}")
    message(FATAL_ERROR "Set ARTIFACTS to the downloaded workflow artifact directory")
endif()
if(NOT DEFINED RELEASE_TAG)
    message(FATAL_ERROR "Set RELEASE_TAG to the release tag")
endif()
if(EXISTS "${OUTPUT}")
    file(
        GLOB
        existing
        "${OUTPUT}/*"
        "${OUTPUT}/.[!.]*"
    )
    if(existing)
        message(FATAL_ERROR "Release asset output must be empty: ${OUTPUT}")
    endif()
endif()

set(source "${ARTIFACTS}/textscope-source-recipes")
file(
    GLOB assets
    LIST_DIRECTORIES FALSE
    "${source}/textscope-${VERSION}-source.tar.gz"
    "${ARTIFACTS}/textscope-standalone-ubuntu-24.04/${RELEASE_TAG}-Linux-X64.tar.gz"
    "${ARTIFACTS}/textscope-standalone-macos-latest/${RELEASE_TAG}-macOS-*.dmg"
    "${ARTIFACTS}/textscope-standalone-ucrt64/${RELEASE_TAG}-Windows-UCRT64-X64.zip"
)
list(LENGTH assets count)
if(NOT
   count
   EQUAL
   4
)
    message(FATAL_ERROR "Expected source, Linux, macOS and Windows assets; found: ${assets}")
endif()

file(MAKE_DIRECTORY "${OUTPUT}")
foreach(asset IN LISTS assets)
    get_filename_component(name "${asset}" NAME)
    configure_file("${asset}" "${OUTPUT}/${name}" COPYONLY)
    release_checksum("${OUTPUT}/${name}")
endforeach()

string(RANDOM LENGTH 12 id)
set(work "${OUTPUT}/recipes-work-${id}")
foreach(recipe homebrew/Formula/textscope.rb arch/PKGBUILD msys2/PKGBUILD)
    configure_file("${source}/${recipe}" "${work}/${recipe}" COPYONLY)
endforeach()
set(recipes "${OUTPUT}/textscope-${VERSION}-recipes.tar.gz")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -E tar czf "${recipes}" --format=gnutar homebrew arch msys2
    WORKING_DIRECTORY "${work}" COMMAND_ERROR_IS_FATAL ANY
)
release_checksum("${recipes}")
file(REMOVE_RECURSE "${work}")
file(
    GLOB files
    LIST_DIRECTORIES FALSE
    "${OUTPUT}/*"
)
set(manifest "")
foreach(path IN LISTS files)
    file(SHA256 "${path}" hash)
    get_filename_component(name "${path}" NAME)
    string(APPEND manifest "${hash}  ${name}\n")
endforeach()
file(WRITE "${OUTPUT}/SHA256SUMS" "${manifest}")
message(
    STATUS "Release assets assembled in ${OUTPUT}; verify packages manually before publication."
)
