// Part of the Krolmeister Project (2019-2026).

// The switch for the engine's test and query aids: they are declared and built only where KROL_ENGINE_QUERY is
// defined, which a build for tests (KROL_TEST_TOOLS, see core/CMakeLists.txt) does throughout; never in a client for
// players. Every header that declares aids includes this first.
#pragma once

#if defined(KROL_TEST_TOOLS) && !defined(KROL_ENGINE_QUERY)
#define KROL_ENGINE_QUERY 1
#endif
