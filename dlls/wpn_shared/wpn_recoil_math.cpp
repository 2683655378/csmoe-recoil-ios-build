// Pure portable recoil math. Remake, not recovered packed-engine instructions.
#include "wpn_recoil.h"

namespace recoil_math {
double SpreadAngle(double base, double extra, double cap, double accuracy, bool continuous, bool stable)
{
    if (!Numeric(accuracy) || !Numeric(base) || !Numeric(extra) || !Numeric(cap)) return 0.0;
    const double a = Limit(accuracy, 10.0) > 0.0 ? Limit(accuracy, 10.0) : 0.0;
    const double c = Limit(cap, 3.141592653589793) > 0.0 ? Limit(cap, 3.141592653589793) : 0.0;
    double b = Limit(base, c); if (b < 0.0) b = 0.0;
    double e = Limit(extra, c); if (e < 0.0) e = 0.0;
    if (!continuous || stable) e = 0.0;
    const double cone = b + e > c ? c : b + e;
    return a * cone;
}

int PickSide(int left, int right, int other, double sample)
{
    if (left < 0) left = 0;
    if (right < 0) right = 0;
    if (other < 0) other = 0;
    const int sum = left + right + other;
    if (!sum || !Numeric(sample)) return 2;
    const double x = sample < 0.0 ? 0.0 : (sample > 1.0 ? 1.0 : sample);
    if (x * sum < left) return 0;
    if (x * sum < left + right) return 1;
    if (other > 0) return 2;
    return right > 0 ? 1 : 0;
}
} // namespace recoil_math
