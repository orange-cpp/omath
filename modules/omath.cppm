module;

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <initializer_list>
#include <iomanip>
#include <iterator>
#include <limits>
#include <memory>
#include <memory_resource>
#include <numbers>
#include <numeric>
#include <optional>
#include <queue>
#include <ranges>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#if defined(OMATH_USE_AVX2)
#include <immintrin.h>
#endif

#if defined(OMATH_IMGUI_INTEGRATION)
#include <imgui.h>
#endif

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#if defined(OMATH_GLOW_D3D9)
#include <d3d9.h>
#endif
#if defined(OMATH_GLOW_D3D12)
#include <d3d12.h>
#endif
#if defined(OMATH_GLOW_D3D9) || defined(OMATH_GLOW_D3D12)
#include <wrl/client.h>
#endif
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#elif defined(__linux__) || defined(__unix__)
#include <link.h>
#endif

export module omath;

export {
#include "omath/omath.hpp"
}
