# Everything is fetched at a pinned version, so no package manager is needed.
include(FetchContent)
set(FETCHCONTENT_QUIET ON)

function(pot_fetch_json)
	FetchContent_Declare(nlohmann_json
		URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
		URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)
	set(JSON_BuildTests OFF CACHE INTERNAL "")
	FetchContent_MakeAvailable(nlohmann_json)
endfunction()

function(pot_fetch_commonlib)
	# FetchContent answers CommonLib's own find_package(spdlog) with this copy.
	set(SPDLOG_WCHAR_SUPPORT ON CACHE BOOL "" FORCE)
	set(SPDLOG_INSTALL ON CACHE BOOL "" FORCE)
	FetchContent_Declare(spdlog
		URL https://github.com/gabime/spdlog/archive/refs/tags/v1.16.0.tar.gz
		OVERRIDE_FIND_PACKAGE)
	FetchContent_Declare(directxtk_src
		URL https://github.com/microsoft/DirectXTK/archive/refs/tags/oct2025.tar.gz
		SOURCE_SUBDIR headers-only)
	FetchContent_Declare(rapidcsv
		URL https://github.com/d99kris/rapidcsv/archive/refs/tags/v8.90.tar.gz
		SOURCE_SUBDIR headers-only)
	FetchContent_MakeAvailable(spdlog directxtk_src rapidcsv)
	set(POT_DIRECTXTK_DIR "${directxtk_src_SOURCE_DIR}" CACHE INTERNAL "")
	set(RAPIDCSV_INCLUDE_DIRS "${rapidcsv_SOURCE_DIR}/src" CACHE PATH "" FORCE)
	set(directxtk_DIR "${PROJECT_SOURCE_DIR}/cmake/shims" CACHE PATH "" FORCE)

	set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
	set(ENABLE_SKYRIM_SE OFF CACHE BOOL "" FORCE)
	set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
	set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
	set(COMMONLIB_ENABLE_IPO OFF CACHE BOOL "" FORCE)
	set(COMMONLIB_PREBUILT OFF CACHE BOOL "" FORCE)
	FetchContent_Declare(commonlibsse
		GIT_REPOSITORY https://github.com/alandtse/CommonLibVR.git
		GIT_TAG v22.6.0
		GIT_SHALLOW TRUE
		GIT_SUBMODULES "")
	FetchContent_MakeAvailable(commonlibsse)
endfunction()
