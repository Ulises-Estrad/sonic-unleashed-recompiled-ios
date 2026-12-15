#include "titan_metal.h"
#include <cassert>
#include <initializer_list>

int main()
{
    using namespace TitanMetal;
    // Keep the normal direct path outside Titan. Brightness adjustments and
    // letterboxing continue to request their existing intermediate.
    static_assert(!needsIntermediate(false, false));
    static_assert(needsIntermediate(true, false));
    static_assert(needsIntermediate(false, true));
    static_assert(needsIntermediate(true, true));

    struct Target {} drawable, intermediate, placeholder;
    const Target* missing = nullptr;
    for (auto width : {2796u, 2293u, 1280u})
    {
        const unsigned height = width == 1280 ? 720 : 1290;
        assert(attackSource(&drawable, missing, width, height, 0, 0) == nullptr);
        assert(attackSource(&drawable, &intermediate, width, height, width, height) == nullptr);
        assert(attackSource(&placeholder, &intermediate, width, height, width, height) == nullptr);
        assert(attackSource(&intermediate, &intermediate, width, height, width, height) == &intermediate);
        assert(attackSource(&intermediate, &intermediate, width, height, width+1, height) == nullptr);
        assert(attackSource(&intermediate, &intermediate, width, height, width, height+1) == nullptr);
        assert(attackSource(&intermediate, &intermediate, width, 0, width, 0) == nullptr);
        assert(attackSource(missing, missing, width, height, width, height) == nullptr);
    }
}
