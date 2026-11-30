#pragma once

#include <diptrace/asc.hpp>
#include <diptrace/formats.hpp>

namespace diptrace::detail {

[[nodiscard]] FileIdentity asc_identity(asc::Reader input);

}
