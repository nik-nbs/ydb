#include "hullds_idxsnap_it.h"

namespace NKikimr {

    template class TLevelIndexSnapshot<TKeyLogoBlob, TMemRecLogoBlob, TTwoLevelLogoBlobSstIndex>;
    template class TLevelIndexSnapshot<TKeyLogoBlob, TMemRecLogoBlob, TPackedLogoBlobSstIndex>;
    template class TLevelIndexSnapshot<TKeyBarrier, TMemRecBarrier>;
    template class TLevelIndexSnapshot<TKeyBlock, TMemRecBlock>;

} // NKikimr
