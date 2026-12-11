#include "Model.h"

namespace zoe
{
const std::vector<FactoryBank>& factoryBanks()
{
    static const std::vector<FactoryBank> banks { { "Blank", emptyBank() } };
    return banks;
}
}
