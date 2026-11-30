#include <algorithm>
#define min(a, b) (((a) < (b)) ? (a) : (b))
#define max(a, b) (((a) > (b)) ? (a) : (b))
#include "tex_streaming.hpp"
#undef min
#undef max

int main()
{
    return gta_rh::streaming::DdsLayout::LevelBytes(
               13U, 7U, gta_rh::streaming::DdsLayout::Format::bc1) == 64U ? 0 : 1;
}
