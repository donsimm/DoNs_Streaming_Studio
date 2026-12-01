# dss_youtube: Anbindung an YouTube (P16 A10, Plan 6): Anmeldung bei Google über Loopback mit PKCE,
# Erneuern, Ablage der Token mit dss_secrets. A11: Live-Chat lesen und Kontingent, Ereignisse auf den
# Fluss (dss_events). Qt Core und Network, kein Qt Gui und kein protocol.h (Regel 9).
add_library(dss_youtube STATIC
  youtubeendpoints.h
  youtubeauth.h youtubeauth.cpp
  youtubequota.h youtubequota.cpp # P16 A11
  youtubelivechat.h youtubelivechat.cpp # P16 A11
)
target_include_directories(dss_youtube PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(dss_youtube PUBLIC Qt6::Core Qt6::Network dss_events dss_secrets PRIVATE dss_warnings)
