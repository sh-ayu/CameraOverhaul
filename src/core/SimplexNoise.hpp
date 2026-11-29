// Copyright 2020-2026 Mirsario & Contributors.
// 2D Simplex Noise matching org.joml.SimplexNoise (Stefan Gustavson's algorithm).
// Bedrock / LeviLamina C++ port modified 2026-11-26.
// Released under the GNU General Public License 3.0.
// See LICENSE.md for details.

#pragma once

#include <array>
#include <cmath>
#include <cstdint>

namespace co {

class SimplexNoise {
public:
    static inline float noise(float xin, float yin) noexcept {
        if (!std::isfinite(xin) || !std::isfinite(yin)) return 0.0f;

        static constexpr float F2 = 0.3660254037844386f;  // 0.5 * (sqrt(3) - 1)
        static constexpr float G2 = 0.21132486540518713f; // (3 - sqrt(3)) / 6

        const float s = (xin + yin) * F2;
        const int   i = fastFloor(xin + s);
        const int   j = fastFloor(yin + s);
        const float t = static_cast<float>(i + j) * G2;
        const float X0 = static_cast<float>(i) - t;
        const float Y0 = static_cast<float>(j) - t;
        const float x0 = xin - X0;
        const float y0 = yin - Y0;

        int i1 = 0;
        int j1 = 0;
        if (x0 > y0) {
            i1 = 1;
            j1 = 0;
        } else {
            i1 = 0;
            j1 = 1;
        }

        const float x1 = x0 - static_cast<float>(i1) + G2;
        const float y1 = y0 - static_cast<float>(j1) + G2;
        const float x2 = x0 - 1.0f + 2.0f * G2;
        const float y2 = y0 - 1.0f + 2.0f * G2;

        const int ii = i & 255;
        const int jj = j & 255;
        const auto& tables = getTables();
        const int gi0 = tables.permMod12[ii + tables.perm[jj]];
        const int gi1 = tables.permMod12[ii + i1 + tables.perm[jj + j1]];
        const int gi2 = tables.permMod12[ii + 1 + tables.perm[jj + 1]];

        float n0 = 0.0f;
        float t0 = 0.5f - x0 * x0 - y0 * y0;
        if (t0 >= 0.0f) {
            t0 *= t0;
            n0 = t0 * t0 * gradDot2(gi0, x0, y0);
        }

        float n1 = 0.0f;
        float t1 = 0.5f - x1 * x1 - y1 * y1;
        if (t1 >= 0.0f) {
            t1 *= t1;
            n1 = t1 * t1 * gradDot2(gi1, x1, y1);
        }

        float n2 = 0.0f;
        float t2 = 0.5f - x2 * x2 - y2 * y2;
        if (t2 >= 0.0f) {
            t2 *= t2;
            n2 = t2 * t2 * gradDot2(gi2, x2, y2);
        }

        return 70.0f * (n0 + n1 + n2);
    }

private:
    struct Grad {
        float x;
        float y;
        float z;
    };

    static constexpr Grad kGrad3[12] = {
        { 1,  1,  0}, {-1,  1,  0}, { 1, -1,  0}, {-1, -1,  0},
        { 1,  0,  1}, {-1,  0,  1}, { 1,  0, -1}, {-1,  0, -1},
        { 0,  1,  1}, { 0, -1,  1}, { 0,  1, -1}, { 0, -1, -1},
    };

    static constexpr std::array<uint8_t, 256> kPermBase = {
        151,160,137, 91, 90, 15,131, 13,201, 95, 96, 53,194,233,  7,225,
        140, 36,103, 30, 69,142,  8, 99, 37,240, 21, 10, 23,190,  6,148,
        247,120,234, 75,  0, 26,197, 62, 94,252,219,203,117, 35, 11, 32,
         57,177, 33, 88,237,149, 56, 87,174, 20,125,136,171,168, 68,175,
         74,165, 71,134,139, 48, 27,166, 77,146,158,231, 83,111,229,122,
         60,211,133,230,220,105, 92, 41, 55, 46,245, 40,244,102,143, 54,
         65, 25, 63,161,  1,216, 80, 73,209, 76,132,187,208, 89, 18,169,
        200,196,135,130,116,188,159, 86,164,100,109,198,173,186,  3, 64,
         52,217,226,250,124,123,  5,202, 38,147,118,126,255, 82, 85,212,
        207,206, 59,227, 47, 16, 58, 17,182,189, 28, 42,223,183,170,213,
        119,248,152,  2, 44,154,163, 70,221,153,101,155,167, 43,172,  9,
        129, 22, 39,253, 19, 98,108,110, 79,113,224,232,178,185,112,104,
        218,246, 97,228,251, 34,242,193,238,210,144, 12,191,179,162,241,
         81, 51,145,235,249, 14,239,107, 49,192,214, 31,181,199,106,157,
        184, 84,204,176,115,121, 50, 45,127,  4,150,254,138,236,205, 93,
        222,114, 67, 29, 24, 72,243,141,128,195, 78, 66,215, 61,156,180,
    };

    struct Tables {
        std::array<uint8_t, 512> perm{};
        std::array<uint8_t, 512> permMod12{};

        constexpr Tables() {
            for (int i = 0; i < 512; ++i) {
                perm[static_cast<size_t>(i)]      = kPermBase[static_cast<size_t>(i & 255)];
                permMod12[static_cast<size_t>(i)] = static_cast<uint8_t>(perm[static_cast<size_t>(i)] % 12);
            }
        }
    };

    static inline Tables const& getTables() noexcept {
        static const Tables kTables{};
        return kTables;
    }

    static inline int fastFloor(float x) noexcept {
        if (!std::isfinite(x)) return 0;
        constexpr float kLimit = 536870912.0f; // 2^29: exact in float32, avoids UB in static_cast<int> and i + j
        if (x >= kLimit) return static_cast<int>(kLimit);
        if (x <= -kLimit) return static_cast<int>(-kLimit);
        const int xi = static_cast<int>(x);
        return x < static_cast<float>(xi) ? (xi - 1) : xi;
    }

    static constexpr float gradDot2(int gi, float x, float y) noexcept {
        return kGrad3[gi].x * x + kGrad3[gi].y * y;
    }
};

} // namespace co
