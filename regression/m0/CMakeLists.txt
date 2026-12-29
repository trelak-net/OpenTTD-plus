# The probe uses the normal game objects and a separate, headless entry point.
set_property(SOURCE "${CMAKE_SOURCE_DIR}/src/corridor.cpp" DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY COMPILE_DEFINITIONS WITH_M0_PROBE)
add_executable(openttd_m0 tunnel.cpp underground.cpp portals.cpp geometry.cpp urban.cpp mainline.cpp investment.cpp design.cpp probe.h)
target_include_directories(openttd_m0 PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(openttd_m0 PRIVATE openttd_lib openttd::media openttd::basesets)
set_target_properties(openttd_m0 PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

add_test(NAME m0_classic_tunnel
    COMMAND openttd_m0 check "${CMAKE_CURRENT_SOURCE_DIR}/tunnel.sav"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
set_tests_properties(m0_classic_tunnel PROPERTIES TIMEOUT 60)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME m11_underground_rail
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/underground.py" "$<TARGET_FILE:openttd_m0>" "${CMAKE_CURRENT_SOURCE_DIR}/tunnel.sav"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
set_tests_properties(m11_underground_rail PROPERTIES TIMEOUT 90)

add_test(NAME m12_portal_passage
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/portals.py" "$<TARGET_FILE:openttd_m0>"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
set_tests_properties(m12_portal_passage PROPERTIES TIMEOUT 90)

add_test(NAME m2_alignment
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/geometry.py" "$<TARGET_FILE:openttd_m0>"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
set_tests_properties(m2_alignment PROPERTIES TIMEOUT 180)

add_test(NAME m3_urban_rail
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/urban.py" "$<TARGET_FILE:openttd_m0>"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
set_tests_properties(m3_urban_rail PROPERTIES TIMEOUT 180)

add_test(NAME m4_main_lines
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/mainline.py" "$<TARGET_FILE:openttd_m0>"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
set_tests_properties(m4_main_lines PROPERTIES TIMEOUT 180)

add_test(NAME m5_investments
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/investment.py" "$<TARGET_FILE:openttd_m0>"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
set_tests_properties(m5_investments PROPERTIES TIMEOUT 180)

add_test(NAME m6_design
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/design.py" "$<TARGET_FILE:openttd_m0>"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
)
set_tests_properties(m6_design PROPERTIES TIMEOUT 180)
