// Entry point of the test executable.
//
// The test binary declares the library's opt-in objects itself, exactly like a consumer would:
// `promise::Logger` enables diagnostics, and `promise::Memcheck()` tracks promise lifetimes and
// reports leaks when `main` returns. Neither is a global with a destructor inside the library.

#include "TestCommon.h"

#include <catch2/catch_session.hpp>

int
main(int argc, char* argv[]) {
   promise::Logger logger{};

#ifdef JSPROCPP_MEMCHECK
   auto const check = promise::Memcheck();
#endif

   return Catch::Session().run(argc, argv);
}
