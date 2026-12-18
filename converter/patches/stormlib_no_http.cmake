# Run by FetchContent (PATCH_COMMAND) inside the StormLib source tree.
#
# StormLib can open an MPQ over HTTP ("http:" prefix) and for that links WinINet (InternetOpen, HttpSendRequest...).
# The converter only reads MPQ files from the player's disk, but an unsigned .exe that imports those functions looks
# like a downloader to antivirus and browser download protection, and one flagged program blocks the whole zip.
# This turns the HTTP stream provider into the "no stream" one, so nothing in the program refers to WinINet.
# It stops the build if StormLib's source no longer looks like this, so the patch cannot silently stop working.
set(f "src/FileStream.cpp")
file(READ "${f}" s)
string(REGEX REPLACE "BaseMpq_Init,([ \t\r\n]+)BaseHttp_Init," "BaseMpq_Init,\\1BaseNone_Init," t "${s}")
if(t STREQUAL s)
  message(FATAL_ERROR "stormlib_no_http: the StreamBaseInit table of StormLib's ${f} changed; update converter/patches/stormlib_no_http.cmake")
endif()
file(WRITE "${f}" "${t}")
