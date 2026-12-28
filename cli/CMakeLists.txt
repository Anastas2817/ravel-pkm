# Headless command-line smoke check: no Qt or event loop required.
add_executable(ravel-demo main.cpp)
target_link_libraries(ravel-demo PRIVATE ravel::app)
