// dicxx: distage for C++26. This header includes all of the library.
#pragma once

// first: it says what the compiler lacks, before anything else fails
#include "dicxx/version.hpp"

#include "dicxx/annotations.hpp"
#include "dicxx/axis.hpp"
#include "dicxx/binding.hpp"
#include "dicxx/factory.hpp"
#include "dicxx/functoid.hpp"
#include "dicxx/injector.hpp"
#include "dicxx/key.hpp"
#include "dicxx/locator.hpp"
#include "dicxx/module.hpp"
#include "dicxx/plan.hpp"
#include "dicxx/planner.hpp"
#include "dicxx/provider.hpp"
#include "dicxx/resource.hpp"
#include "dicxx/set.hpp"
// plan_static needs static storage for the tables of a plan (P3491), which the frontend without
// static reflection does not have yet
#if DICXX_DEFINE_STATIC
#include "dicxx/static_plan.hpp"
#endif
#include "dicxx/subcontext.hpp"
#include "dicxx/type_id.hpp"
#include "dicxx/verify.hpp"
