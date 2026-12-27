file(GLOB POT_PLUGIN_SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(PathOfTamriel SHARED ${POT_PLUGIN_SOURCES})
target_compile_features(PathOfTamriel PRIVATE cxx_std_23)
target_include_directories(PathOfTamriel PRIVATE include src)
target_precompile_headers(PathOfTamriel PRIVATE src/PCH.h)
target_link_libraries(PathOfTamriel PRIVATE pot_core CommonLibSSE::CommonLibSSE)
target_compile_definitions(PathOfTamriel PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
	POT_VERSION_MAJOR=${PROJECT_VERSION_MAJOR} POT_VERSION_MINOR=${PROJECT_VERSION_MINOR} POT_VERSION_PATCH=${PROJECT_VERSION_PATCH})
