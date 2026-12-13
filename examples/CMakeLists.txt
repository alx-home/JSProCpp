# Examples are plain console programs, so they use add_executable (win32_executable produces a
# WIN32 GUI target expecting WinMain).
set(JSPROCPP_EXAMPLES
  quick_start
  error_handling
  pool_dispatch
  async_primitives
)

foreach(example IN LISTS JSPROCPP_EXAMPLES)
  add_executable(jsprocpp_example_${example} ${example}.cpp)

  set_target_properties(jsprocpp_example_${example} PROPERTIES
    CXX_STANDARD 23
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS ON
  )

  target_link_libraries(jsprocpp_example_${example} PRIVATE alx-home::jsprocpp)

  if(MSVC)
    target_compile_options(jsprocpp_example_${example} PRIVATE /W4 /WX)
  else()
    target_compile_options(jsprocpp_example_${example} PRIVATE -Wall -Wextra -Werror)
  endif()
endforeach()
