#include "core/version.hpp"

#ifndef MSCORE_VERSION
#error "MSCORE_VERSION must be defined by the build"
#endif

namespace mscore {

const char *core_version()
{
	return MSCORE_VERSION;
}

} // namespace mscore
