#include "hullds_idxsnap_it.h"

namespace NKikimr {

    template class TLevelIndexSnapshot<TKeyLogoBlob, TMemRecLogoBlob, TSplitLogoBlobSstIndex>;
    template class TLevelIndexSnapshot<TKeyLogoBlob, TMemRecLogoBlob, TStepLowLogoBlobSstIndex>;
    template class TLevelIndexSnapshot<TKeyLogoBlob, TMemRecLogoBlob, TPackedLogoBlobSstIndex>;
    template class TLevelIndexSnapshot<TKeyBarrier, TMemRecBarrier>;
    template class TLevelIndexSnapshot<TKeyBlock, TMemRecBlock>;

} // NKikimr
