# CommonLibSSE-NG only needs DirectXTK's SimpleMath header (in RE/S/State.h). Building the whole
# library needs the Windows shader compiler, so this stands in with the headers alone.
if(NOT TARGET Microsoft::DirectXTK)
	add_library(pot_directxtk_headers INTERFACE IMPORTED GLOBAL)
	target_include_directories(pot_directxtk_headers INTERFACE "${POT_DIRECTXTK_DIR}/Inc")
	add_library(Microsoft::DirectXTK ALIAS pot_directxtk_headers)
endif()
set(directxtk_FOUND TRUE)
