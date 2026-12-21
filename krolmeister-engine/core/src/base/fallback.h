// Part of the Krolmeister Project (2019-2026).

// KROL_FALLBACK(name, detail): marks a place where the engine meets a form it does not handle and goes on with a
// default. In a build for tests (KROL_TEST_TOOLS) the hit is reported (testhooks::fallback); in every other build the
// macro is nothing and its arguments are not evaluated.
#pragma once

#ifdef KROL_TEST_TOOLS
#include "../testaids/testhooks.h"
#define KROL_FALLBACK(name, detail) ::krol::testhooks::fallback((name), (detail))
#else
#define KROL_FALLBACK(name, detail) ((void)0)
#endif
