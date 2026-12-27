add_library(PathOfTamriel SHARED src/main.cpp)
target_compile_features(PathOfTamriel PRIVATE cxx_std_23)
target_link_libraries(PathOfTamriel PRIVATE CommonLibSSE::CommonLibSSE nlohmann_json::nlohmann_json)
